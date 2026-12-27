// PasswordDialog.cpp: 实现文件
//

#include "RemoteClient.h"
#include "afxdialogex.h"
#include "PasswordDialog.h"


// CPasswordDialog 对话框

IMPLEMENT_DYNAMIC(CPasswordDialog, CDialogEx)

CPasswordDialog::CPasswordDialog(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_PASSWORD, pParent)
	, password(_T(""))
{

}

CPasswordDialog::~CPasswordDialog()
{
}

void CPasswordDialog::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Text(pDX, IDC_EDIT1, password);
}


BEGIN_MESSAGE_MAP(CPasswordDialog, CDialogEx)
	ON_WM_DESTROY()
	ON_BN_CLICKED(IDOK, &CPasswordDialog::OnBnClickedOk)
	ON_BN_CLICKED(IDCANCEL, &CPasswordDialog::OnBnClickedCancel)
END_MESSAGE_MAP()


// CPasswordDialog 消息处理程序

void CPasswordDialog::OnDestroy()
{
	UpdateData(TRUE);

	CDialogEx::OnDestroy();

	// TODO: 在此处添加消息处理程序代码
}

void CPasswordDialog::OnBnClickedOk()
{
	// TODO: 在此添加控件通知处理程序代码
	CDialogEx::OnOK();
}

void CPasswordDialog::OnBnClickedCancel()
{
	// TODO: 在此添加控件通知处理程序代码
	CDialogEx::OnCancel();
}
