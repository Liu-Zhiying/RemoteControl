#pragma once
#include "afxdialogex.h"
#include "ControllerBase.h"
#include <d3dx9tex.h>
#include <d3d9.h>
#include <deque>
#include <vector>

class H264Decoder;

class CRemoteControlDialog : public CDialogEx
{
    DECLARE_DYNAMIC(CRemoteControlDialog)

public:
    CRemoteControlDialog(CWnd* pParent = nullptr);
    virtual ~CRemoteControlDialog();

#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_REMOTECTRL_DIALOG };
#endif

protected:
    virtual void DoDataExchange(CDataExchange* pDX);
    virtual BOOL OnInitDialog();
    DECLARE_MESSAGE_MAP()

private:
    IDirect3D9* pD3d9Obj;
    IDirect3DDevice9* pDevice;

    bool lButtonSetLast;
    bool rButtonSetLast;
    bool mButtonSetLast;

    afx_msg LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam);
    afx_msg void OnDestroy();
    afx_msg void OnTimer(UINT_PTR nIDEvent);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg void OnMouseMove(UINT nFlags, CPoint point);
    void OnMouseButtonStatusChange(UINT nFlags, CPoint point);

    int backBufferWidth;
    int backBufferHeight;
    bool ResetDevice(int width, int height);

public:
    class CRemoteControlController : public CControllerBase
    {
    public:
        CRemoteControlController(CRemoteControlDialog& _dlg);
        ~CRemoteControlController();

        struct DecodeTask
        {
            std::vector<uint8_t> h264Data;
            int width;
            int height;
            int cursorX;
            int cursorY;
        };

        struct DecodedFrame
        {
            int width;
            int height;
            int cursorX;
            int cursorY;
            std::vector<uint8_t> bgra;
            UINT ms;
        };

        bool InitNetworkThread() { return CControllerBase::InitNetworkThread(dlg); }
        DWORD GetUpdateIneterval() { return 10; }

        bool StartDecodeThread();
        void StopDecodeThread();

        void EnqueueDecodeTask(DecodeTask&& task);
        bool PopupDecodedFrame(DecodedFrame& out);

        SIZE GetFrameSize();
        void UpdateFrameTime();
        void ClearTimeoutFrame();

        virtual LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam) override;
        virtual LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam) override;

    private:
        static unsigned __stdcall DecodeThreadProc(void* param);
        void DecodeThreadMain();

        CRemoteControlDialog& dlg;

        // 解码线程
        HANDLE              hDecodeThread;
        HANDLE              hDecodeEvent;      // auto-reset event，有新任务/停止时被 set
        volatile LONG       decodeRunning;     // 0 = 停止，1 = 运行
        volatile LONG       decodeNeedKeyframe; // 解码队列丢帧后，需等下一个关键帧

        CRITICAL_SECTION    decodeCs;
        std::deque<DecodeTask> decodeQueue;

        // 渲染队列
        CRITICAL_SECTION    renderCs;
        std::deque<DecodedFrame> renderQueue;

        // 帧尺寸
        CRITICAL_SECTION    frameSizeCs;
        int lastFrameWidth;
        int lastFrameHeight;
    } remoteControlController;

    afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnMButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnMButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
    afx_msg void OnRButtonDown(UINT nFlags, CPoint point);
    afx_msg void OnLButtonDblClk(UINT nFlags, CPoint point);
    afx_msg void OnMButtonDblClk(UINT nFlags, CPoint point);
    afx_msg void OnXButtonDblClk(UINT nFlags, UINT nButton, CPoint point);
    afx_msg void OnChar(UINT nChar, UINT nRepCnt, UINT nFlags);
    virtual BOOL PreTranslateMessage(MSG* pMsg);
    afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
    afx_msg void OnKeyUp(UINT nChar, UINT nRepCnt, UINT nFlags);
};