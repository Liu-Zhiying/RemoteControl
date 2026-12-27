#pragma once
#include "afxdialogex.h"
#include "ControllerBase.h"
#include <d3dx9tex.h>
#include <d3d9.h>
#include <list>

class H264Decoder;   // 定义在 H264Decoder.h，仅在 .cpp 中 include

// CRemoteControlDialog 对话框

class CRemoteControlDialog : public CDialogEx
{
	DECLARE_DYNAMIC(CRemoteControlDialog)

public:
	CRemoteControlDialog(CWnd* pParent = nullptr);   // 标准构造函数
	virtual ~CRemoteControlDialog();

	// 对话框数据
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_REMOTECTRL_DIALOG };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV 支持
	virtual BOOL OnInitDialog();

	DECLARE_MESSAGE_MAP()

private:
	IDirect3D9* pD3d9Obj;
	IDirect3DDevice9* pDevice;
	H264Decoder* pH264Decoder;

	bool lButtonSetLast;
	bool rButtonSetLast;
	bool mButtonSetLast;

	afx_msg LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam);
	afx_msg void OnDestroy();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);

	void OnMouseButtonStatusChange(UINT nFlags, CPoint point);

public:

	class CRemoteControlController : public CControllerBase
	{
	public:
		CRemoteControlController(CRemoteControlDialog& _dlg) : dlg(_dlg) {};
		struct FrameInfo
		{
			INT width;
			INT height;
			INT cursorX;
			INT cursorY;
			UINT ms;
			IDirect3DSurface9* pSurface;
		};
		void InsertNewFrame(FrameInfo& info)
		{
			buffer.push_back(info);
			if (buffer.size() > 20)
			{
				FrameInfo frameInfo = buffer.back();
				frameInfo.pSurface->Release();
				buffer.pop_back();
			}
		}
		bool InitNetworkThread() { return CControllerBase::InitNetworkThread(dlg); }
		FrameInfo PopupFrame()
		{
			FrameInfo info = {};
			info.pSurface = NULL;
			if (buffer.size())
			{
				info = buffer.front();
				buffer.pop_front();
			}
			return info;
		}
		void ClearTimeoutFrame()
		{
			auto case_func = [](FrameInfo& info) {
				return info.ms > 200;
				};

			for (FrameInfo& info : buffer)
			{
				if (case_func(info) && info.pSurface != NULL)
					info.pSurface->Release();
			}

			buffer.remove_if(case_func);
		}
		void UpdateFrameTime()
		{
			for (FrameInfo& info : buffer)
				info.ms += 10;
		}
		SIZE GetFrameSize()
		{
			if (buffer.size() != 0)
				return { buffer.begin()->width, buffer.begin()->height };
			else
				return {};
		}
		DWORD GetUpdateIneterval() { return 10; }
		~CRemoteControlController()
		{
			for (FrameInfo& info : buffer)
			{
				if (info.pSurface != NULL)
					info.pSurface->Release();
			}
		}

		virtual LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam) override;
		virtual LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam) override;

	private:
		std::list<FrameInfo> buffer;
		CRemoteControlDialog& dlg;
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