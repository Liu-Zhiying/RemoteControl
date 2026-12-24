#pragma once
#include "afxdialogex.h"
#include <string>

// CFileNetTransOperationDialog 对话框

class CFileNetTransOperationDialog : public CDialogEx
{
	DECLARE_DYNAMIC(CFileNetTransOperationDialog)

	CStatic status;
	CButton cancel;
	HANDLE hNetworkThread;
	CFont font;
	bool finished;
	bool canceled;
	void OnSysCommand(UINT nID, LPARAM lParam);

public:
	CFileNetTransOperationDialog(CWnd* pParent = nullptr);   // 标准构造函数
	virtual ~CFileNetTransOperationDialog();
	bool isSend;
	std::wstring pathRoot;
	std::wstring remotePathRoot;
	HWND noticeWnd;
	afx_msg void OnDestroy();
	afx_msg void OnBnClickedCancelprogeess();
	afx_msg void OnGetMinMaxInfo(MINMAXINFO* lpMMI);
	afx_msg LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnTransResult(WPARAM wParam, LPARAM lParam);

	afx_msg LRESULT OnContinueProgress(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnShowProgress(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnRetryProgress(WPARAM wParam, LPARAM lParam);

	afx_msg LRESULT OnEndDialog(WPARAM wParam, LPARAM lParam);
// 对话框数据
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_PROGRESS_DIALOG };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV 支持

	DECLARE_MESSAGE_MAP()
public:
	virtual BOOL OnInitDialog();
};
#define WM_END_DIALOG (WM_USER + 200)

