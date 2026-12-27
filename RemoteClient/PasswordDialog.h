#pragma once
#include "afxdialogex.h"


// CPasswordDialog 对话框

class CPasswordDialog : public CDialogEx
{
	DECLARE_DYNAMIC(CPasswordDialog)

public:
	CPasswordDialog(CWnd* pParent = nullptr);   // 标准构造函数
	virtual ~CPasswordDialog();

// 对话框数据
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_PASSWORD };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV 支持

	DECLARE_MESSAGE_MAP()
private:
	CString password;
public:
	afx_msg void OnDestroy();
	CString GetPassword() { return password; }
	afx_msg void OnBnClickedOk();
	afx_msg void OnBnClickedCancel();
};
