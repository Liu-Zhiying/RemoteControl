#pragma once
#include "afxdialogex.h"
#include "ControllerBase.h"
#include <d3dx9tex.h>
#include <d3d9.h>
#include <list>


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
	

public:

	afx_msg LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam);
	afx_msg void OnDestroy();
	afx_msg void OnTimer(UINT_PTR nIDEvent);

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
		virtual bool InitNetworkThread() override { return CControllerBase::InitNetworkThread(dlg); }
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
};
