// RemoteControlDialog.cpp
#include "RemoteClient.h"
#include "afxdialogex.h"
#include "ClientExt.h"
#include "NetworkThreadEntry.h"
#include "RemoteControlDialog.h"
#include "Server Files/ScreenCapture.h"
#include "Server Files/dbgprint.h"
#include "H264Decoder.h"
#include <d3d9.h>
#include <d3dx9tex.h>
#include <algorithm>
#include <process.h>     // _beginthreadex
#include <cstring>

// 显示像素格式切换：
//   0 = BGRA / RGBA 模式（D3DFMT_A8R8G8B8），默认
//   1 = YUY2 模式（D3DFMT_YUY2）
// 也可在 项目属性 -> C/C++ -> 预处理器 中定义 REMOTE_CLIENT_USE_YUY2=1 来覆盖。
#ifndef REMOTE_CLIENT_USE_YUY2
#define REMOTE_CLIENT_USE_YUY2 0
#endif

IMPLEMENT_DYNAMIC(CRemoteControlDialog, CDialogEx)

// =====================================================================
// Controller 构造 / 析构
// =====================================================================

CRemoteControlDialog::CRemoteControlController::CRemoteControlController(
    CRemoteControlDialog& _dlg)
    : dlg(_dlg)
    , hDecodeThread(nullptr)
    , hDecodeEvent(nullptr)
    , decodeRunning(0)
    , decodeNeedKeyframe(0)
    , lastFrameWidth(0)
    , lastFrameHeight(0)
{
    InitializeCriticalSection(&decodeCs);
    InitializeCriticalSection(&renderCs);
    InitializeCriticalSection(&frameSizeCs);
}

CRemoteControlDialog::CRemoteControlController::~CRemoteControlController()
{
    StopDecodeThread();

    DeleteCriticalSection(&frameSizeCs);
    DeleteCriticalSection(&renderCs);
    DeleteCriticalSection(&decodeCs);
}

// =====================================================================
// 解码线程（Windows API：_beginthreadex + CRITICAL_SECTION + CONDITION_VARIABLE）
// =====================================================================
bool CRemoteControlDialog::CRemoteControlController::StartDecodeThread()
{
    if (hDecodeThread != nullptr)
        return true;

    // auto-reset event：每次 Set 只放行一个等待者；解码线程是唯一等待者
    if (hDecodeEvent == nullptr)
    {
        hDecodeEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (hDecodeEvent == nullptr)
            return false;
    }

    InterlockedExchange(&decodeRunning, 1);
    InterlockedExchange(&decodeNeedKeyframe, 0);
    hDecodeThread = (HANDLE)_beginthreadex(
        nullptr, 0,
        &CRemoteControlController::DecodeThreadProc,
        this, 0, nullptr);
    if (hDecodeThread == nullptr)
    {
        InterlockedExchange(&decodeRunning, 0);
        return false;
    }
    return true;
}

void CRemoteControlDialog::CRemoteControlController::StopDecodeThread()
{
    if (hDecodeThread == nullptr)
        return;

    InterlockedExchange(&decodeRunning, 0);
    if (hDecodeEvent != nullptr)
        SetEvent(hDecodeEvent);   // 唤醒等待中的解码线程做退出检查

    WaitForSingleObject(hDecodeThread, INFINITE);
    CloseHandle(hDecodeThread);
    hDecodeThread = nullptr;

    EnterCriticalSection(&decodeCs);
    decodeQueue.clear();
    LeaveCriticalSection(&decodeCs);

    EnterCriticalSection(&renderCs);
    renderQueue.clear();
    LeaveCriticalSection(&renderCs);
}

unsigned __stdcall CRemoteControlDialog::CRemoteControlController::DecodeThreadProc(void* param)
{
    CRemoteControlController* pThis = static_cast<CRemoteControlController*>(param);
    pThis->DecodeThreadMain();
    return 0;
}

void CRemoteControlDialog::CRemoteControlController::DecodeThreadMain()
{
    H264Decoder decoder;

    LARGE_INTEGER freq = {};
    QueryPerformanceFrequency(&freq);

    while (InterlockedCompareExchange(&decodeRunning, 1, 1) != 0)
    {
        // 先从队列取一个任务；队列为空则等待事件
        DecodeTask task;
        bool hasTask = false;

        EnterCriticalSection(&decodeCs);
        if (!decodeQueue.empty())
        {
            task = std::move(decodeQueue.front());
            decodeQueue.pop_front();
            hasTask = true;
        }
        LeaveCriticalSection(&decodeCs);

        if (!hasTask)
        {
            // 队列空：等待事件（有 Enqueue 或 Stop 时被 SetEvent 唤醒）
            WaitForSingleObject(hDecodeEvent, INFINITE);
            continue;
        }

        // 队列溢出时丢过帧，参考帧链可能断了；丢弃非关键帧直到下一个 IDR。
        if (InterlockedExchange(&decodeNeedKeyframe, 0) != 0)
            decoder.RequireKeyframe();

        if (task.h264Data.empty())
            continue;

        // ---- 计时：decodeFrame ----
        LARGE_INTEGER t0, t1, t2;
        QueryPerformanceCounter(&t0);

        if (!decoder.decodeFrame(task.h264Data.data(), task.h264Data.size()))
            continue;

        QueryPerformanceCounter(&t1);

        int w = decoder.frameWidth();
        int h = decoder.frameHeight();
        if (w <= 0 || h <= 0)
            continue;

        DecodedFrame frame;
        frame.width = w;
        frame.height = h;
        frame.cursorX = task.cursorX;
        frame.cursorY = task.cursorY;
        frame.ms = 0;
#if REMOTE_CLIENT_USE_YUY2
        frame.bgra.resize((size_t)w * h * 2);
        if (!decoder.convertFrameToYUV422(frame.bgra.data(), w * 2))
            continue;
#else
        frame.bgra.resize((size_t)w * h * 4);
        if (!decoder.convertFrameToBGRA(frame.bgra.data(), w * 4))
            continue;
#endif


        QueryPerformanceCounter(&t2);

        // 打印：decode / convert / total 三段耗时
        const double decodeMs = (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
        const double convertMs = (t2.QuadPart - t1.QuadPart) * 1000.0 / freq.QuadPart;
        const double totalMs = (t2.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
        dbgprintf("decode=%.2f ms, convert=%.2f ms, total=%.2f ms (%dx%d, in=%lld bytes)\n",
            decodeMs, convertMs, totalMs, w, h, (long long)task.h264Data.size());

        // 记录最新帧尺寸
        EnterCriticalSection(&frameSizeCs);
        lastFrameWidth = w;
        lastFrameHeight = h;
        LeaveCriticalSection(&frameSizeCs);

        // 放入渲染队列
        EnterCriticalSection(&renderCs);
        while (renderQueue.size() >= 20)
            renderQueue.pop_front();
        renderQueue.push_back(std::move(frame));
        LeaveCriticalSection(&renderCs);
    }
}
// =====================================================================
// 任务提交 / 结果获取 / 队列辅助
// =====================================================================

void CRemoteControlDialog::CRemoteControlController::EnqueueDecodeTask(DecodeTask&& task)
{
    EnterCriticalSection(&decodeCs);
    if (decodeQueue.size() >= 20)
    {
        // 关键的参考帧可能被丢掉，后续 P 帧无法正确解码；清空队列并等待下一个 IDR。
        decodeQueue.clear();
        InterlockedExchange(&decodeNeedKeyframe, 1);
    }
    decodeQueue.push_back(std::move(task));
    LeaveCriticalSection(&decodeCs);

    if (hDecodeEvent != nullptr)
        SetEvent(hDecodeEvent);   // 唤醒解码线程（auto-reset，最多放行一个等待者）
}

bool CRemoteControlDialog::CRemoteControlController::PopupDecodedFrame(DecodedFrame& out)
{
    EnterCriticalSection(&renderCs);
    if (renderQueue.empty())
    {
        LeaveCriticalSection(&renderCs);
        return false;
    }
    out = std::move(renderQueue.front());
    renderQueue.pop_front();
    LeaveCriticalSection(&renderCs);
    return true;
}

SIZE CRemoteControlDialog::CRemoteControlController::GetFrameSize()
{
    EnterCriticalSection(&frameSizeCs);
    SIZE s = { (LONG)lastFrameWidth, (LONG)lastFrameHeight };
    LeaveCriticalSection(&frameSizeCs);
    return s;
}

void CRemoteControlDialog::CRemoteControlController::UpdateFrameTime()
{
    EnterCriticalSection(&renderCs);
    for (DecodedFrame& f : renderQueue)
        f.ms += 10;
    LeaveCriticalSection(&renderCs);
}

void CRemoteControlDialog::CRemoteControlController::ClearTimeoutFrame()
{
    EnterCriticalSection(&renderCs);
    while (!renderQueue.empty() && renderQueue.front().ms > 200)
        renderQueue.pop_front();
    LeaveCriticalSection(&renderCs);
}

// =====================================================================
// Controller 消息处理
// =====================================================================

LRESULT CRemoteControlDialog::CRemoteControlController::OnThreadReady(WPARAM wParam, LPARAM lParam)
{
    switch (wParam)
    {
    case THREAD_READY_MSGLOOP:
        SocketInit(ServerInfo::ipAddress, ServerInfo::port);
        break;
    case THREAD_READY_SOCKET_READY:
        break;
    case THREAD_READY_SOCKET_FAILED:
        dlg.MessageBox(_T("Socket operation error!"), _T("Operation Error:"), MB_OK);
        dlg.EndDialog(0);
        break;
    default:
        break;
    }
    return 0;
}

LRESULT CRemoteControlDialog::CRemoteControlController::OnMessageRecv(WPARAM wParam, LPARAM lParam)
{
    Message* pMessage = (Message*)wParam;
    if (pMessage != NULL)
    {
        if (!CControllerBase::DecryptoMessage(pMessage))
        {
            dlg.MessageBox(_T("Network package decrypto error!"), _T("Error:"), MB_OK);
            dlg.EndDialog(0);
            return 0;
        }

        if (pMessage->getTypeId() == Message::MessageTypeIds::MT_ImageType)
        {
            int32_t width = 0, height = 0, cursorX = 0, cursorY = 0;
            bytelen_t imageDataByteLen = 0;
            void* pImageData = NULL;

            do
            {
                pImageData = ScreenImageTransHelper::getImageRawDataInMessage(
                    *pMessage, &imageDataByteLen);
                if (pImageData == NULL ||
                    !ScreenImageTransHelper::getFrontInfoInMessage(*pMessage,
                        &width, &height, &cursorX, &cursorY))
                    break;

                if (imageDataByteLen <= 0)
                    break;

                // 只拷贝数据并投入解码队列，解码在独立线程完成
                DecodeTask task;
                task.h264Data.assign(
                    static_cast<const uint8_t*>(pImageData),
                    static_cast<const uint8_t*>(pImageData) + imageDataByteLen);
                task.width = width;
                task.height = height;
                task.cursorX = cursorX;
                task.cursorY = cursorY;

                EnqueueDecodeTask(std::move(task));
            } while (false);
        }
        else if (pMessage->getTypeId() == Message::MessageTypeIds::MT_WinKernelInfoType)
        {
            Message* pNewMessage = CREATE_EMPTY_MESSAGE();
            pNewMessage->setTypeIdAndEmptyContent(
                Message::MessageTypeIds::MT_RemoteControlRequest);
            MessageSend(pNewMessage);
        }
        DESTROY_MESSAGE(pMessage);
    }
    return 0;
}

// =====================================================================
// Dialog 构造 / 析构 / 消息映射
// =====================================================================

CRemoteControlDialog::CRemoteControlDialog(CWnd* pParent /*=nullptr*/)
    : CDialogEx(IDD_REMOTECTRL_DIALOG, pParent)
    , pD3d9Obj(NULL)
    , pDevice(NULL)
    , lButtonSetLast(false)
    , rButtonSetLast(false)
    , mButtonSetLast(false)
    , backBufferWidth(0)
    , backBufferHeight(0)
    , remoteControlController(*this)
{
}

CRemoteControlDialog::~CRemoteControlDialog()
{
}

void CRemoteControlDialog::DoDataExchange(CDataExchange* pDX)
{
    CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CRemoteControlDialog, CDialogEx)
    ON_WM_DESTROY()
    ON_WM_TIMER()
    ON_WM_SIZE()
    ON_MESSAGE(WM_THREADNOTIFY, OnThreadReady)
    ON_MESSAGE(WM_RECVMSG, OnMessageRecv)
    ON_WM_MOUSEMOVE()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_MBUTTONDOWN()
    ON_WM_MBUTTONUP()
    ON_WM_RBUTTONUP()
    ON_WM_RBUTTONDOWN()
    ON_WM_LBUTTONDBLCLK()
    ON_WM_MBUTTONDBLCLK()
    ON_WM_XBUTTONDBLCLK()
    ON_WM_CHAR()
    ON_WM_KEYDOWN()
    ON_WM_KEYUP()
END_MESSAGE_MAP()

// =====================================================================
// OnInitDialog / OnDestroy
// =====================================================================

BOOL CRemoteControlDialog::OnInitDialog()
{
    CDialogEx::OnInitDialog();

    int iStep = 0;
    do
    {
        RECT clientRect = {};
        clientRect.right = 1920;
        clientRect.bottom = 1080;
        AdjustWindowRectEx(&clientRect,
            (DWORD)GetWindowLongPtr(*this, GWL_STYLE), FALSE,
            (DWORD)GetWindowLongPtr(*this, GWL_EXSTYLE));

        SetWindowPos(NULL, 0, 0, clientRect.right - clientRect.left,
            clientRect.bottom - clientRect.top, SWP_NOMOVE);

        SetWindowLongPtr(this->GetSafeHwnd(), GWL_STYLE,
            GetWindowLongPtr(this->GetSafeHwnd(), GWL_STYLE) | WS_SIZEBOX);

        // 先启动解码线程
        if (!remoteControlController.StartDecodeThread())
            break;

        iStep = 1;

        // 再启动网络线程
        if (!remoteControlController.InitNetworkThread())
            break;

        iStep = 2;

        pD3d9Obj = Direct3DCreate9(DIRECT3D_VERSION);
        if (pD3d9Obj == NULL)
            break;

        iStep = 3;

        D3DPRESENT_PARAMETERS parameter = {};
        parameter.Windowed = TRUE;
        parameter.SwapEffect = D3DSWAPEFFECT_DISCARD;
        parameter.Flags = 0;
        // 2x MSAA 后台缓冲 + YUY2 离屏表面 StretchRect 时，部分驱动只呈现画面上半部分。
        // 这里只是 2D 视频呈现，不需要 MSAA；ResetDevice 中必须保持同样设置。
        parameter.MultiSampleType = D3DMULTISAMPLE_NONE;
        parameter.hDeviceWindow = *this;
        if (FAILED(pD3d9Obj->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
            *this, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameter,
            &pDevice)) && FAILED(pD3d9Obj->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                *this, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &parameter,
                &pDevice)))
            break;

        iStep = 4;

        {
            RECT actualClientRect = {};
            GetClientRect(&actualClientRect);
            backBufferWidth = actualClientRect.right - actualClientRect.left;
            backBufferHeight = actualClientRect.bottom - actualClientRect.top;
        }

        if (!SetTimer(0, remoteControlController.GetUpdateIneterval(), NULL) ||
            !SetTimer(1, 25, NULL))
            break;

        return TRUE;
    } while (false);

    switch (iStep)
    {
    case 0: this->MessageBox(_T("Decode thread create failed\n"), _T("Error:"), MB_OK); break;
    case 1: this->MessageBox(_T("Network thread create failed\n"), _T("Error:"), MB_OK); break;
    case 2: this->MessageBox(_T("DirectX9 object create failed\n"), _T("Error:"), MB_OK); break;
    case 3: this->MessageBox(_T("DirectX9 device create failed\n"), _T("Error:"), MB_OK); break;
    case 4: this->MessageBox(_T("Create timer failed\n"), _T("Error:"), MB_OK); break;
    default: break;
    }
    return TRUE;
}

void CRemoteControlDialog::OnDestroy()
{
    CDialogEx::OnDestroy();

    // 先停网络线程（停止产生新解码任务）
    remoteControlController.DeInitNetworkThread();
    // 再停解码线程（等待当前帧解码完成）
    remoteControlController.StopDecodeThread();

    if (pDevice != NULL) { pDevice->Release(); pDevice = NULL; }
    if (pD3d9Obj != NULL) { pD3d9Obj->Release(); pD3d9Obj = NULL; }
}

bool CRemoteControlDialog::ResetDevice(int width, int height)
{
    if (pDevice == NULL || width <= 0 || height <= 0)
        return false;

    if (width == backBufferWidth && height == backBufferHeight)
        return true;

    // 窗口客户区尺寸变化后，后台缓冲必须同步调整。
    // 否则 Present 会把旧尺寸的后台缓冲硬缩放到客户区，画面比例/清晰度异常，
    // 与原帧坐标对应的鼠标映射也会出现偏差。
    D3DPRESENT_PARAMETERS parameter = {};
    parameter.Windowed = TRUE;
    parameter.SwapEffect = D3DSWAPEFFECT_DISCARD;
    parameter.Flags = 0;
    parameter.MultiSampleType = D3DMULTISAMPLE_NONE;
    parameter.hDeviceWindow = GetSafeHwnd();
    parameter.BackBufferWidth = (UINT)width;
    parameter.BackBufferHeight = (UINT)height;

    HRESULT hr = pDevice->Reset(&parameter);
    if (FAILED(hr))
    {
        static HRESULT lastLoggedHr = S_OK;
        if (hr != lastLoggedHr)
        {
            dbgprintf("ResetDevice(%dx%d) failed: 0x%08X\n",
                width, height, (unsigned)hr);
            lastLoggedHr = hr;
        }

        // 设备丢失时后台缓冲尺寸未知，置 0 让后续 OnTimer 继续尝试 Reset
        backBufferWidth = 0;
        backBufferHeight = 0;
        return false;
    }

    backBufferWidth = width;
    backBufferHeight = height;
    return true;
}

void CRemoteControlDialog::OnSize(UINT nType, int cx, int cy)
{
    CDialogEx::OnSize(nType, cx, cy);

    if (nType == SIZE_MINIMIZED || cx <= 0 || cy <= 0)
        return;

    ResetDevice(cx, cy);
}

// =====================================================================
// Timer
// =====================================================================

void CRemoteControlDialog::OnTimer(UINT_PTR nIDEvent)
{
    switch (nIDEvent)
    {
    case 0:
    {
        remoteControlController.UpdateFrameTime();
        break;
    }
    case 1:
    {
        // 若 WM_SIZE 时设备处于丢失状态，或客户区尺寸与后台缓冲不一致，这里再补一次
        {
            RECT clientRect = {};
            GetClientRect(&clientRect);
            ResetDevice(clientRect.right - clientRect.left, clientRect.bottom - clientRect.top);
        }

        remoteControlController.ClearTimeoutFrame();

        CRemoteControlController::DecodedFrame frame;
        if (remoteControlController.PopupDecodedFrame(frame) &&
            frame.width > 0 && frame.height > 0)
        {
            IDirect3DSurface9* pSurface = nullptr;
#if REMOTE_CLIENT_USE_YUY2
            const D3DFORMAT surfaceFormat = D3DFMT_YUY2;
            const int srcPitch = frame.width * 2;
#else
            const D3DFORMAT surfaceFormat = D3DFMT_A8R8G8B8;
            const int srcPitch = frame.width * 4;
#endif
            if (SUCCEEDED(pDevice->CreateOffscreenPlainSurface(
                frame.width, frame.height,
                surfaceFormat, D3DPOOL_DEFAULT, &pSurface, NULL)))
            {
                D3DLOCKED_RECT lockRectInfo = {};
                if (SUCCEEDED(pSurface->LockRect(&lockRectInfo, NULL, 0)))
                {
                    const uint8_t* src = frame.bgra.data();
                    uint8_t* dst = static_cast<uint8_t*>(lockRectInfo.pBits);
                    for (int y = 0; y < frame.height; ++y)
                    {
                        memcpy(dst + (size_t)y * lockRectInfo.Pitch,
                            src + (size_t)y * srcPitch,
                            srcPitch);
                    }
                    pSurface->UnlockRect();

                    IDirect3DSurface9* pBackSurface = NULL;
                    if (!FAILED(pDevice->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackSurface)))
                    {
                        RECT sourceRect = { 0, 0, frame.width, frame.height };
                        // 整帧拉伸铺满整个后台缓冲（窗口客户区），不要留黑边。
                        if (!FAILED(pDevice->StretchRect(pSurface, &sourceRect,
                            pBackSurface, NULL, D3DTEXF_LINEAR)))
                            pDevice->Present(NULL, NULL, NULL, NULL);
                        pBackSurface->Release();
                    }
                }
                pSurface->Release();
            }
        }
        break;
    }
    default:
        break;
    }

    CDialogEx::OnTimer(nIDEvent);
}

// =====================================================================
// 消息转发
// =====================================================================

LRESULT CRemoteControlDialog::OnThreadReady(WPARAM wParam, LPARAM lParam)
{
    return remoteControlController.OnThreadReady(wParam, lParam);
}

LRESULT CRemoteControlDialog::OnMessageRecv(WPARAM wParam, LPARAM lParam)
{
    return remoteControlController.OnMessageRecv(wParam, lParam);
}

// =====================================================================
// 鼠标 / 键盘（保持原样）
// =====================================================================

void CRemoteControlDialog::OnMouseMove(UINT nFlags, CPoint point)
{
    RECT clientRect = {};
    GetClientRect(&clientRect);

    SIZE clientSize = { clientRect.right - clientRect.left, clientRect.bottom - clientRect.top };
    SIZE frameSize = remoteControlController.GetFrameSize();

    if (frameSize.cx <= 0 || frameSize.cy <= 0 ||
        clientSize.cx <= 0 || clientSize.cy <= 0)
        return CDialogEx::OnMouseMove(nFlags, point);

    double xPercent = (double)point.x / (double)clientSize.cx;
    double yPercent = (double)point.y / (double)clientSize.cy;

    CursorPos framePoint = {};
    Message* pMessage = CREATE_EMPTY_MESSAGE();
    framePoint.x = (LONG)(frameSize.cx * xPercent);
    framePoint.y = (LONG)(frameSize.cy * yPercent);
    pMessage->setContentAndTypeId(framePoint);
    remoteControlController.MessageSend(pMessage);

    bool lButtonSet = nFlags & MK_LBUTTON;
    bool rButtonSet = nFlags & MK_RBUTTON;
    bool mButtonSet = nFlags & MK_MBUTTON;

    if (lButtonSet != lButtonSetLast ||
        mButtonSet != mButtonSetLast ||
        rButtonSet != rButtonSetLast)
    {
        MouseButtonInfo info;
        pMessage = CREATE_EMPTY_MESSAGE();

        if (lButtonSet != lButtonSetLast)
        {
            if (lButtonSet) info.lButtonDown = 1;
            else            info.lButtonUp = 1;
        }
        if (mButtonSet != mButtonSetLast)
        {
            if (mButtonSet) info.mButtonDown = 1;
            else            info.mButtonUp = 1;
        }
        if (rButtonSet != rButtonSetLast)
        {
            if (rButtonSet) info.rButtonDown = 1;
            else            info.rButtonUp = 1;
        }

        pMessage->setContentAndTypeId(info);
        remoteControlController.MessageSend(pMessage);
    }

    lButtonSetLast = lButtonSet;
    mButtonSetLast = mButtonSet;
    rButtonSetLast = rButtonSet;

    CDialogEx::OnMouseMove(nFlags, point);
}

void CRemoteControlDialog::OnMouseButtonStatusChange(UINT nFlags, CPoint point)
{
    Message* pMessage = CREATE_EMPTY_MESSAGE();

    bool lButtonSet = nFlags & MK_LBUTTON;
    bool rButtonSet = nFlags & MK_RBUTTON;
    bool mButtonSet = nFlags & MK_MBUTTON;

    MouseButtonInfo info;

    if (lButtonSet != lButtonSetLast)
    {
        if (lButtonSet) info.lButtonDown = 1;
        else            info.lButtonUp = 1;
    }
    if (mButtonSet != mButtonSetLast)
    {
        if (mButtonSet) info.mButtonDown = 1;
        else            info.mButtonUp = 1;
    }
    if (rButtonSet != rButtonSetLast)
    {
        if (rButtonSet) info.rButtonDown = 1;
        else            info.rButtonUp = 1;
    }

    pMessage->setContentAndTypeId(info);
    remoteControlController.MessageSend(pMessage);

    lButtonSetLast = lButtonSet;
    mButtonSetLast = mButtonSet;
    rButtonSetLast = rButtonSet;
}

void CRemoteControlDialog::OnLButtonDown(UINT nFlags, CPoint point)
{
    OnMouseButtonStatusChange(nFlags, point);
    CDialogEx::OnLButtonDown(nFlags, point);
}
void CRemoteControlDialog::OnLButtonUp(UINT nFlags, CPoint point)
{
    OnMouseButtonStatusChange(nFlags, point);
    CDialogEx::OnLButtonUp(nFlags, point);
}
void CRemoteControlDialog::OnMButtonDown(UINT nFlags, CPoint point)
{
    OnMouseButtonStatusChange(nFlags, point);
    CDialogEx::OnMButtonDown(nFlags, point);
}
void CRemoteControlDialog::OnMButtonUp(UINT nFlags, CPoint point)
{
    OnMouseButtonStatusChange(nFlags, point);
    CDialogEx::OnMButtonUp(nFlags, point);
}
void CRemoteControlDialog::OnRButtonUp(UINT nFlags, CPoint point)
{
    OnMouseButtonStatusChange(nFlags, point);
    CDialogEx::OnRButtonUp(nFlags, point);
}
void CRemoteControlDialog::OnRButtonDown(UINT nFlags, CPoint point)
{
    OnMouseButtonStatusChange(nFlags, point);
    CDialogEx::OnRButtonDown(nFlags, point);
}

void CRemoteControlDialog::OnLButtonDblClk(UINT nFlags, CPoint point)
{
    Message* pMessage = CREATE_EMPTY_MESSAGE();
    MouseButtonInfo info;
    info.lButtonDbClick = 1;
    pMessage->setContentAndTypeId(info);
    remoteControlController.MessageSend(pMessage);
    CDialogEx::OnLButtonDblClk(nFlags, point);
}
void CRemoteControlDialog::OnMButtonDblClk(UINT nFlags, CPoint point)
{
    Message* pMessage = CREATE_EMPTY_MESSAGE();
    MouseButtonInfo info;
    info.mButtonDbClick = 1;
    pMessage->setContentAndTypeId(info);
    remoteControlController.MessageSend(pMessage);
    CDialogEx::OnMButtonDblClk(nFlags, point);
}
void CRemoteControlDialog::OnXButtonDblClk(UINT nFlags, UINT nButton, CPoint point)
{
    Message* pMessage = CREATE_EMPTY_MESSAGE();
    MouseButtonInfo info;
    info.rButtonDbClick = 1;
    pMessage->setContentAndTypeId(info);
    remoteControlController.MessageSend(pMessage);
    CDialogEx::OnXButtonDblClk(nFlags, nButton, point);
}

void CRemoteControlDialog::OnChar(UINT nChar, UINT nRepCnt, UINT nFlags)
{
    Message* msg = CREATE_EMPTY_MESSAGE();
    CharInputInfo info = {};
    info._char = nChar;
    info.count = nRepCnt;
    msg->setContentAndTypeId(info);
    remoteControlController.MessageSend(msg);
    CDialogEx::OnChar(nChar, nRepCnt, nFlags);
}

BOOL CRemoteControlDialog::PreTranslateMessage(MSG* pMsg)
{
    if (pMsg->message == WM_KEYDOWN)
    {
        if (pMsg->wParam == VK_RETURN)
        {
            CRemoteControlDialog::OnKeyDown(pMsg->wParam,
                LOWORD(pMsg->lParam), HIWORD(pMsg->wParam));
            return TRUE;
        }
    }
    return CDialogEx::PreTranslateMessage(pMsg);
}

void CRemoteControlDialog::OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
    Message* msg = CREATE_EMPTY_MESSAGE();
    VirtualKeyInfo info = {};
    info.vkCode = nChar;
    info.count = nRepCnt;
    info.isKeyDown = 1;
    msg->setContentAndTypeId(info);
    remoteControlController.MessageSend(msg);
}

void CRemoteControlDialog::OnKeyUp(UINT nChar, UINT nRepCnt, UINT nFlags)
{
    Message* msg = CREATE_EMPTY_MESSAGE();
    VirtualKeyInfo info = {};
    info.vkCode = nChar;
    info.count = nRepCnt;
    info.isKeyUp = 1;
    msg->setContentAndTypeId(info);
    remoteControlController.MessageSend(msg);
}