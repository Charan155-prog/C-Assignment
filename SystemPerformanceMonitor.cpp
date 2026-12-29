
// SystemPerformanceMonitor.cpp : Defines the class behaviors for the application.
//

#include "pch.h"
#include "framework.h"
#include "SystemPerformanceMonitor.h"
#include "SystemPerformanceMonitorDlg.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif


// CSystemPerformanceMonitorApp

BEGIN_MESSAGE_MAP(CSystemPerformanceMonitorApp, CWinApp)
	ON_COMMAND(ID_HELP, &CWinApp::OnHelp)
END_MESSAGE_MAP()


// CSystemPerformanceMonitorApp construction

CSystemPerformanceMonitorApp::CSystemPerformanceMonitorApp()
{
	// support Restart Manager
	m_dwRestartManagerSupportFlags = AFX_RESTART_MANAGER_SUPPORT_RESTART;

	// TODO: add construction code here,
	// Place all significant initialization in InitInstance
}


// The one and only CSystemPerformanceMonitorApp object

CSystemPerformanceMonitorApp theApp;


// CSystemPerformanceMonitorApp initialization

BOOL CSystemPerformanceMonitorApp::InitInstance()
{
	// InitCommonControlsEx() is required on Windows XP if an application
	// manifest specifies use of ComCtl32.dll version 6 or later to enable
	// visual styles.  Otherwise, any window creation will fail.
	INITCOMMONCONTROLSEX InitCtrls;
	InitCtrls.dwSize = sizeof(InitCtrls);
	// Set this to include all the common control classes you want to use
	// in your application.
	InitCtrls.dwICC = ICC_WIN95_CLASSES;
	if (!InitCommonControlsEx(&InitCtrls))
    {
        AfxMessageBox(_T("Failed to initialize Windows common controls."));
        return FALSE;
    }

    if (!CWinApp::InitInstance())
        return FALSE;


	AfxEnableControlContainer();

	// Activate "Windows Native" visual manager for enabling themes in MFC controls
	CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerWindows));

	// Keep any MFC profile settings under this application name.
	SetRegistryKey(_T("SystemPerformanceMonitor"));

	CSystemPerformanceMonitorDlg dlg;
	m_pMainWnd = &dlg;
	INT_PTR nResponse = dlg.DoModal();
	if (nResponse == IDOK)
	{
		// TODO: Place code here to handle when the dialog is
		//  dismissed with OK
	}
	else if (nResponse == IDCANCEL)
	{
		// TODO: Place code here to handle when the dialog is
		//  dismissed with Cancel
	}
	else if (nResponse == -1)
	{
		TRACE(traceAppMsg, 0, "Warning: dialog creation failed, so application is terminating unexpectedly.\n");
		TRACE(traceAppMsg, 0, "Warning: if you are using MFC controls on the dialog, you cannot #define _AFX_NO_MFC_CONTROLS_IN_DIALOGS.\n");
	}

	m_pMainWnd = nullptr;

#if !defined(_AFXDLL) && !defined(_AFX_NO_MFC_CONTROLS_IN_DIALOGS)
	ControlBarCleanUp();
#endif

	// Since the dialog has been closed, return FALSE so that we exit the
	//  application, rather than start the application's message pump.
	return FALSE;
}

