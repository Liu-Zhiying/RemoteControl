#pragma once
#include "afxdialogex.h"


// CFileTransDlg 对话框

class CFileTransDlg : public CDialogEx
{
	DECLARE_DYNAMIC(CFileTransDlg)

public:
	CFileTransDlg(DWORD dwIpAddress, WORD wPort, CWnd* pParent = nullptr);   // 标准构造函数
	virtual ~CFileTransDlg();

// 对话框数据
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_FILETRANS_DIALOG };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV 支持

	DECLARE_MESSAGE_MAP()

private:
	HANDLE hNetworkThread;
	DWORD dwIpAddress;
	WORD wPort;
public:
	afx_msg LRESULT OnThreadReady(WPARAM wParam, LPARAM lParam);
	afx_msg void OnShowWindow(BOOL bShow, UINT nStatus);
	afx_msg LRESULT OnMessageRecv(WPARAM wParam, LPARAM lParam);
	afx_msg void OnTvnItemChangedView(NMHDR* pNMHDR, LRESULT* pResult);
private:
	CImageList viewImageList;
	CTreeCtrl viewCtrl;
	CEdit pathCtrl;
	CStatic statusText;
	HTREEITEM lastSelectedItem;
};
