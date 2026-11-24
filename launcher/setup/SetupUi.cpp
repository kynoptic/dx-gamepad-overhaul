#include "SetupUi.h"

#include "SetupEngine.h"
#include "SetupFindings.h"
#include "SetupInstall.h"

#pragma warning(push, 0)
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#pragma warning(pop)

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

#pragma comment(lib, "comctl32.lib")

using SetupFindings::Action;
using SetupFindings::Id;
using SetupFindings::Tier;

namespace
{
    const wchar_t* const kszTitle = L"Deus Ex Gamepad Overhaul Setup";
    const wchar_t* const kszVcRuntimeUrl = L"https://aka.ms/vs/17/release/vc_redist.x86.exe";
    //Fixed here, not in the payload: the damaged-Setup page needs it when the payload can't be read.
    const wchar_t* const kszDownloadsUrl = L"https://github.com/kynoptic/dx-gamepad-overhaul/releases";
    const wchar_t* const kszReportFooter =
        L"Report a problem opens the overhaul's problem page and shows you a report file to attach. Nothing is sent "
        L"until you post it.";
    const int kInstallDonePercent = 88; //from here on the files are being copied, so Cancel is off

    //Button IDs: one per action, and the few that only some pages use.
    int ActionId(Action e) { return e == Action::Cancel ? IDCANCEL : 1000 + static_cast<int>(e); }
    enum : int
    {
        kNext = 2001,
        kUpdate,
        kUninstallStart,
        kUninstallConfirm,
        kPlay,
        kClose,
        kChooseOther,
        kOpenDownloads,
    };

    struct CPage
    {
        std::wstring sMain, sContent, sExpanded, sFooter, sVerify;
        bool bVerifyChecked = false;
        PCWSTR pszIcon = nullptr;
        std::vector<std::pair<int, std::wstring>> Buttons; //the first is the default
        std::vector<std::pair<int, std::wstring>> Radios;
        bool bProgress = false;
        std::vector<TASKDIALOG_BUTTON> TdButtons, TdRadios;
        TASKDIALOGCONFIG Cfg = {};
    };

    std::wstring Link(Action e)
    {
        //A link sits at the end of a sentence, so it can say more than a button label.
        const wchar_t* pszText = e == Action::ChooseFolder ? L"Choose a different folder" : SetupFindings::ActionLabel(e);
        return L"<a href=\"" + std::to_wstring(static_cast<int>(e)) + L"\">" + pszText + L"</a>";
    }

    //Findings reported after an attempt: their way out is Close, not Cancel.
    bool AfterAttempt(Id eId)
    {
        return eId == Id::BuildFailedVersion || eId == Id::BuildFailedOther || eId == Id::InstallFailed ||
               eId == Id::InstallNotRestored || eId == Id::InstallLeftovers;
    }

    //More than three buttons wrap onto a second row beside the details expander.
    const size_t kMaxActionButtons = 2;

    std::wstring OwnPath()
    {
        wchar_t sz[MAX_PATH * 2] = {};
        GetModuleFileNameW(nullptr, sz, MAX_PATH * 2);
        return sz;
    }

    std::wstring Parent(const std::wstring& s)
    {
        const size_t Slash = s.find_last_of(L'\\');
        return Slash == std::wstring::npos ? std::wstring() : s.substr(0, Slash);
    }

    class CWizard
    {
    public:
        CWizard(HINSTANCE hInstance, const std::vector<std::wstring>& Args, const std::wstring& sPayloadFile)
            : m_hInstance(hInstance), m_Args(Args), m_sPayloadFile(sPayloadFile)
        {
        }

        ~CWizard()
        {
            if (m_Worker.joinable())
                m_Worker.join();
        }

        int Run()
        {
            std::unique_ptr<CPage> First = Start();
            if (!First)
                return 0;
            Show(std::move(First));
            SetupInstall::RemoveAfterExit(m_sRemoveOnExit);
            return m_iExit;
        }

    private:
        //------------------------------------------------------------ flow

        std::unique_ptr<CPage> Start()
        {
            std::wstring sError;
            const bool bPayload = SetupEngine::LoadPayload(m_sPayloadFile, m_P, sError);
            m_Report.Line(L"setup: version " + SetupEngine::Utf8ToWide(PayloadArchive::Meta(m_P.A, "version")));
            const std::wstring sPreview = Arg(L"/preview");
            if (!sPreview.empty())
            {
                m_bPreview = true;
                return Preview(sPreview);
            }
            //Uninstall works from the install record alone, so even a damaged copy can remove the overhaul.
            if (HasArg(L"/uninstall"))
            {
                m_sGame = Parent(Parent(OwnPath()));
                if (SetupInstall::InstalledVersion(m_sGame).empty())
                {
                    for (const GameLocator::Candidate& C : SetupInstall::FindGames())
                    {
                        if (C.bHasOverhaul)
                        {
                            m_sGame = C.sPath;
                            break;
                        }
                    }
                }
                return UninstallConfirm();
            }
            if (!bPayload)
            {
                m_Report.Line(L"setup: " + sError);
                return Damaged();
            }
            const std::wstring sGame = Arg(L"/game");
            if (!sGame.empty())
            {
                m_sGame = sGame;
                return AfterGameChosen();
            }
            m_Games = SetupInstall::FindGames();
            size_t Ready = 0;
            for (const GameLocator::Candidate& C : m_Games)
                Ready += C.bHasCommunityUpdate && C.bHasTranscended ? 1 : 0;
            if (m_Games.empty())
                return Finding(Id::GameNotFound);
            if (Ready > 1)
                return Choose();
            m_sGame = m_Games.front().sPath;
            return AfterGameChosen();
        }

        std::unique_ptr<CPage> AfterGameChosen()
        {
            m_Report.Line(L"setup: game folder " + m_sGame);
            m_sInstalled = SetupInstall::InstalledVersion(m_sGame);
            return m_sInstalled.empty() ? CheckAndShow() : AlreadyInstalled();
        }

        //Checks the game and shows the first stop, or the Ready page with any warnings.
        std::unique_ptr<CPage> CheckAndShow()
        {
            m_Check = SetupInstall::Gather(m_P, m_sGame);
            m_Findings = SetupFindings::Evaluate(m_Check.Facts);
            for (const Id eId : m_Findings)
            {
                m_Report.Line(L"setup: finding " + SetupFindings::Describe(eId, m_Check.Params).sTitle);
                if (SetupFindings::TierOf(eId) == Tier::Stop)
                    return Finding(eId);
            }
            return ReadyPage();
        }

        void StartWork()
        {
            m_Percent = 0;
            m_bDone = false;
            m_bCancel = false;
            {
                std::lock_guard<std::mutex> Lock(m_Mutex);
                m_sStep = L"Getting ready";
            }
            if (m_Worker.joinable())
                m_Worker.join();
            m_Worker = std::thread([this]()
            {
                auto OnProgress = [this](int iPercent, const wchar_t* pszStep)
                {
                    m_Percent = iPercent;
                    std::lock_guard<std::mutex> Lock(m_Mutex);
                    m_sStep = pszStep;
                };
                m_Build = SetupEngine::BuildDeusEx(m_P, m_sGame, m_Check.Source, m_Report, OnProgress, &m_bCancel);
                m_bInstalled = false;
                if (m_Build.eOutcome == SetupEngine::BuildOutcome::Built)
                {
                    m_Result = SetupInstall::Install(m_P, m_sGame, m_Build.sPackage, m_Opt, m_Report, OnProgress);
                    m_bInstalled = m_Result.bOk;
                }
                SaveReport();
                m_bDone = true;
            });
        }

        std::unique_ptr<CPage> WorkFinished()
        {
            if (m_Worker.joinable())
                m_Worker.join();
            switch (m_Build.eOutcome)
            {
            case SetupEngine::BuildOutcome::Cancelled:
                return Cancelled();
            case SetupEngine::BuildOutcome::PatchesDontFit:
                return Finding(Id::BuildFailedVersion);
            case SetupEngine::BuildOutcome::Failed:
                return Finding(Id::BuildFailedOther);
            default:
                break;
            }
            if (!m_bInstalled)
            {
                //The install says which: everything put back, some originals left beside their places, or an
                //earlier install's set-aside files left alone.
                const Id eFront = m_Result.Notes.empty() ? Id::InstallFailed : m_Result.Notes.front();
                const Id eFailure = eFront == Id::InstallNotRestored || eFront == Id::InstallLeftovers ? eFront : Id::InstallFailed;
                m_Check.Params.LeftFiles = m_Result.Params.LeftFiles;
                return Finding(eFailure);
            }
            std::vector<Id> Notes = m_Result.Notes;
            if (!m_Build.bMatchesRelease)
                Notes.insert(Notes.begin(), Id::BuildUnmatched);
            return Done(Notes);
        }

        //------------------------------------------------------------ pages

        std::unique_ptr<CPage> NewPage()
        {
            std::unique_ptr<CPage> P(new CPage);
            P->pszIcon = TD_INFORMATION_ICON;
            return P;
        }

        void AddReportFooter(CPage& Page, const std::vector<Action>& Actions)
        {
            if (std::find(Actions.begin(), Actions.end(), Action::ReportProblem) != Actions.end())
                Page.sFooter = kszReportFooter;
        }

        std::unique_ptr<CPage> Finding(Id eId)
        {
            const SetupFindings::Message M = SetupFindings::Describe(eId, m_Check.Params.sGameFolder.empty() ? Params() : m_Check.Params);
            std::unique_ptr<CPage> P = NewPage();
            P->pszIcon = TD_WARNING_ICON;
            P->sMain = M.sTitle;
            P->sContent = M.sBody;
            for (const Action e : M.Actions)
            {
                if (e == Action::Cancel)
                    continue;
                if (P->Buttons.size() < kMaxActionButtons)
                    P->Buttons.emplace_back(ActionId(e), SetupFindings::ActionLabel(e));
                else
                    P->sContent += L"  " + Link(e);
            }
            P->sContent += L"\n\n" + M.sGameState;
            if (std::find(M.Actions.begin(), M.Actions.end(), Action::Cancel) != M.Actions.end())
                P->Buttons.emplace_back(IDCANCEL, AfterAttempt(eId) ? L"Close" : SetupFindings::ActionLabel(Action::Cancel));
            AddReportFooter(*P, M.Actions);
            P->sExpanded = Details();
            m_eShown = eId;
            return P;
        }

        std::unique_ptr<CPage> Choose()
        {
            std::unique_ptr<CPage> P = NewPage();
            P->sMain = L"Which copy of Deus Ex?";
            P->sContent = L"I found more than one. Choose the one to add the overhaul to.";
            for (size_t i = 0; i < m_Games.size(); ++i)
            {
                const GameLocator::Candidate& C = m_Games[i];
                const wchar_t* pszState = C.bHasOverhaul                                     ? L"has the overhaul"
                                          : C.bHasCommunityUpdate && C.bHasTranscended       ? L"ready for the overhaul"
                                          : C.bHasCommunityUpdate                            ? L"needs Transcended"
                                                                                             : L"needs the Community Update";
                P->Radios.emplace_back(static_cast<int>(3000 + i), C.sPath + L"  (" + pszState + L")");
            }
            P->Buttons = {{kNext, L"Next"}, {ActionId(Action::ChooseFolder), L"Another folder..."}, {IDCANCEL, L"Cancel"}};
            return P;
        }

        std::unique_ptr<CPage> ReadyPage()
        {
            std::unique_ptr<CPage> P = NewPage();
            const bool bUpdate = !m_sInstalled.empty();
            P->sMain = bUpdate ? L"Ready to update" : L"Ready to install";
            P->sContent = L"Found Deus Ex in " + m_sGame + L".";
            bool bWarned = false;
            for (const Id eId : m_Findings)
            {
                const SetupFindings::Message M = SetupFindings::Describe(eId, m_Check.Params);
                if (M.eTier != Tier::Warn)
                    continue;
                P->sContent += L"\n\n" + M.sTitle + L"\n" + M.sBody;
                for (const Action e : M.Actions)
                    if (e != Action::Install && e != Action::Cancel)
                        P->sContent += L"  " + Link(e);
                bWarned = true;
            }
            P->sContent += bWarned ? L"\n\n" + std::wstring(SetupFindings::Describe(Id::FrameworkDiffers, Params()).sGameState)
                                   : L"\n\nIt takes about a minute. Your game stays exactly as it is, and Uninstall removes "
                                     L"the overhaul completely.";
            if (bWarned)
                P->pszIcon = TD_WARNING_ICON;
            P->Buttons = {{ActionId(Action::Install), bUpdate ? (m_sInstalled == Version() ? L"Repair" : L"Update") : L"Install"},
                          {kChooseOther, L"Choose a different folder"},
                          {IDCANCEL, L"Cancel"}};
            P->sVerify = L"Put a shortcut on my desktop";
            P->bVerifyChecked = m_Opt.bDesktopShortcut;
            P->sExpanded = Details();
            return P;
        }

        std::unique_ptr<CPage> AlreadyInstalled()
        {
            std::unique_ptr<CPage> P = NewPage();
            const bool bSame = m_sInstalled == Version();
            P->sMain = L"The Gamepad Overhaul is already installed";
            P->sContent = L"Version " + SetupEngine::Utf8ToWide(m_sInstalled) + L" is installed in " + m_sGame + L". " +
                          (bSame ? L"This is the same version; Repair puts back any of its files that went missing or changed."
                                 : L"This Setup has version " + SetupEngine::Utf8ToWide(Version()) + L".");
            P->Buttons = {{kUpdate, bSame ? L"Repair" : L"Update"},
                          {kUninstallStart, L"Uninstall"},
                          {ActionId(Action::ReportProblem), SetupFindings::ActionLabel(Action::ReportProblem)},
                          {kClose, L"Close"}};
            P->sFooter = kszReportFooter;
            return P;
        }

        std::unique_ptr<CPage> Working()
        {
            std::unique_ptr<CPage> P = NewPage();
            P->sMain = m_sInstalled.empty() ? L"Installing the Gamepad Overhaul" : L"Updating the Gamepad Overhaul";
            P->sContent = L"Getting ready";
            P->bProgress = true;
            P->Buttons = {{IDCANCEL, L"Cancel"}};
            return P;
        }

        std::unique_ptr<CPage> Done(const std::vector<Id>& Notes)
        {
            std::unique_ptr<CPage> P = NewPage();
            P->sMain = L"Ready to play";
            P->sContent = std::wstring(L"Start Deus Ex from the Deus Ex Gamepad Overhaul shortcut") +
                          (m_Opt.bDesktopShortcut ? L" on your desktop or in the Start menu." : L" in the Start menu.") +
                          L" Connect a DualSense by USB for everything: trigger effects, HD haptics and the controller's "
                          L"speaker. Other controllers get rumble, the layout, the wheels and the prompts.";
            std::vector<Action> All;
            for (const Id eId : Notes)
            {
                const SetupFindings::Message M = SetupFindings::Describe(eId, m_Result.Params);
                P->sContent += L"\n\n" + M.sTitle + L"\n" + M.sBody;
                for (const Action e : M.Actions)
                {
                    P->sContent += L"  " + Link(e);
                    All.push_back(e);
                }
            }
            AddReportFooter(*P, All);
            P->Buttons = {{kPlay, L"Play now"}, {kClose, L"Close"}};
            return P;
        }

        std::unique_ptr<CPage> Cancelled()
        {
            std::unique_ptr<CPage> P = NewPage();
            P->sMain = L"Install cancelled";
            P->sContent = L"Nothing in your game was changed.";
            P->Buttons = {{kClose, L"Close"}};
            return P;
        }

        std::unique_ptr<CPage> UninstallConfirm()
        {
            std::unique_ptr<CPage> P = NewPage();
            P->sMain = L"Remove the Gamepad Overhaul?";
            P->sContent = L"From " + m_sGame + L". Your saves and the rest of your game stay as they are, and Deus Ex starts "
                          L"from its usual shortcut again.";
            P->sVerify = L"Also remove my overhaul settings";
            P->bVerifyChecked = false;
            P->Buttons = {{kUninstallConfirm, L"Uninstall"}, {IDCANCEL, L"Cancel"}};
            return P;
        }

        std::unique_ptr<CPage> UninstallDone(const SetupInstall::Result& R)
        {
            std::unique_ptr<CPage> P = NewPage();
            const bool bIncomplete = std::find(R.Notes.begin(), R.Notes.end(), Id::UninstallIncomplete) != R.Notes.end();
            P->sMain = !R.bOk ? L"There was nothing to remove"
                       : bIncomplete ? L"The Gamepad Overhaul is partly removed"
                                     : L"The Gamepad Overhaul is removed";
            P->sContent = !R.bOk ? L"I couldn't find the overhaul's install record" + (m_sGame.empty() ? std::wstring() : L" in " + m_sGame) +
                                       L", so nothing was changed."
                          : bIncomplete ? L"Most of it is gone; a few files are left for another try."
                                        : L"Deus Ex starts as it did before, from its usual shortcut.";
            if (bIncomplete)
                P->pszIcon = TD_WARNING_ICON;
            for (const Id eId : R.Notes)
            {
                const SetupFindings::Message M = SetupFindings::Describe(eId, R.Params);
                P->sContent += L"\n\n" + M.sTitle + L"\n" + M.sBody + L"  " + Link(Action::OpenGameFolder);
            }
            P->Buttons = {{kClose, L"Close"}};
            return P;
        }

        std::unique_ptr<CPage> Damaged()
        {
            std::unique_ptr<CPage> P = NewPage();
            P->pszIcon = TD_WARNING_ICON;
            P->sMain = L"This copy of Setup is damaged";
            P->sContent = L"Part of it is missing, which usually means the download was cut short. Download it again from "
                          L"the overhaul's page.\n\nNothing on your PC has been changed.";
            P->Buttons = {{kOpenDownloads, L"Open the download page"}, {kClose, L"Close"}};
            return P;
        }

        //------------------------------------------------------------ previews

        std::unique_ptr<CPage> Preview(const std::wstring& sName)
        {
            m_sGame = L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Deus Ex";
            m_Check.Params = Params();
            m_Result.Params = Params();
            const struct { const wchar_t* pszName; Id eId; } Findings[] = {
                {L"game-not-found", Id::GameNotFound}, {L"no-community-update", Id::NoCommunityUpdate},
                {L"no-transcended", Id::NoTranscended}, {L"transcended-replaced", Id::TranscendedReplaced},
                {L"game-running", Id::GameRunning}, {L"cant-write", Id::CantWrite}, {L"low-disk-space", Id::LowDiskSpace},
                {L"build-failed-version", Id::BuildFailedVersion}, {L"build-failed-other", Id::BuildFailedOther},
                {L"install-failed", Id::InstallFailed}, {L"install-not-restored", Id::InstallNotRestored},
                {L"install-leftovers", Id::InstallLeftovers}};
            for (const auto& F : Findings)
                if (sName == F.pszName)
                    return Finding(F.eId);
            if (sName == L"choose")
            {
                GameLocator::Candidate A, B;
                A.sPath = m_sGame;
                A.bHasGame = A.bHasCommunityUpdate = A.bHasTranscended = true;
                B = A;
                B.sPath = L"D:\\GOG Games\\Deus Ex GOTY";
                m_Games = {A, B};
                return Choose();
            }
            if (sName == L"ready")
                return ReadyPage();
            if (sName == L"ready-warnings")
            {
                m_Findings = {Id::NoVcRuntime, Id::TranscendedDiffers};
                return ReadyPage();
            }
            if (sName == L"already")
            {
                m_sInstalled = "0.9.0";
                return AlreadyInstalled();
            }
            if (sName == L"working")
            {
                std::unique_ptr<CPage> P = Working();
                P->sContent = L"Building, about half a minute";
                return P;
            }
            if (sName == L"done")
                return Done({});
            if (sName == L"done-notes")
                return Done({Id::BuildUnmatched, Id::PadSoundsFailed});
            if (sName == L"cancelled")
                return Cancelled();
            if (sName == L"uninstall")
                return UninstallConfirm();
            if (sName == L"uninstall-done")
            {
                SetupInstall::Result R;
                R.bOk = true;
                return UninstallDone(R);
            }
            if (sName == L"uninstall-incomplete")
            {
                SetupInstall::Result R;
                R.bOk = true;
                R.Params = Params();
                R.Notes = {Id::UninstallIncomplete};
                return UninstallDone(R);
            }
            if (sName == L"uninstall-done-kept")
            {
                SetupInstall::Result R;
                R.bOk = true;
                R.Params = Params();
                R.Notes = {Id::ChangedFilesKept};
                return UninstallDone(R);
            }
            return Damaged();
        }

        SetupFindings::Params Params() const
        {
            SetupFindings::Params P;
            P.sGameFolder = m_sGame;
            P.sDrive = L"C:";
            P.NeededMb = 380;
            P.FreeMb = 120;
            P.sLauncherPath = m_sGame + L"\\System\\Deus Ex Gamepad Overhaul.exe";
            P.ChangedFiles = 2;
            P.LeftFiles = 1;
            return P;
        }

        //------------------------------------------------------------ dialog plumbing

        void Fill(CPage& Page)
        {
            TASKDIALOGCONFIG& C = Page.Cfg;
            C = {};
            C.cbSize = sizeof(C);
            C.hInstance = m_hInstance;
            C.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_CALLBACK_TIMER;
            if (Page.bProgress)
                C.dwFlags |= TDF_SHOW_PROGRESS_BAR;
            if (Page.bVerifyChecked)
                C.dwFlags |= TDF_VERIFICATION_FLAG_CHECKED;
            C.pszWindowTitle = kszTitle;
            C.pszMainIcon = Page.pszIcon;
            C.pszMainInstruction = Page.sMain.c_str();
            C.pszContent = Page.sContent.c_str();
            Page.TdButtons.clear();
            for (const auto& B : Page.Buttons)
                Page.TdButtons.push_back({B.first, B.second.c_str()});
            C.cButtons = static_cast<UINT>(Page.TdButtons.size());
            C.pButtons = Page.TdButtons.data();
            C.nDefaultButton = Page.Buttons.empty() ? 0 : Page.Buttons.front().first;
            Page.TdRadios.clear();
            for (const auto& R : Page.Radios)
                Page.TdRadios.push_back({R.first, R.second.c_str()});
            C.cRadioButtons = static_cast<UINT>(Page.TdRadios.size());
            C.pRadioButtons = Page.TdRadios.empty() ? nullptr : Page.TdRadios.data();
            C.nDefaultRadioButton = Page.Radios.empty() ? 0 : Page.Radios.front().first;
            C.pszVerificationText = Page.sVerify.empty() ? nullptr : Page.sVerify.c_str();
            C.pszExpandedInformation = Page.sExpanded.empty() ? nullptr : Page.sExpanded.c_str();
            C.pszExpandedControlText = L"Hide details";
            C.pszCollapsedControlText = L"Show details";
            C.pszFooter = Page.sFooter.empty() ? nullptr : Page.sFooter.c_str();
            C.pszFooterIcon = Page.sFooter.empty() ? nullptr : TD_INFORMATION_ICON;
            C.pfCallback = &CWizard::Callback;
            C.lpCallbackData = reinterpret_cast<LONG_PTR>(this);
            C.cxWidth = 300;
        }

        void Show(std::unique_ptr<CPage> First)
        {
            m_Current = std::move(First);
            Fill(*m_Current);
            BOOL bVerify = FALSE;
            int iRadio = 0;
            TaskDialogIndirect(&m_Current->Cfg, nullptr, &iRadio, &bVerify);
        }

        //Swaps the dialog to another page; the old page's strings stay alive until the next swap.
        void Navigate(std::unique_ptr<CPage> Next)
        {
            m_Previous = std::move(m_Current);
            m_Current = std::move(Next);
            m_bVerify = m_Current->bVerifyChecked;
            m_iRadio = m_Current->Radios.empty() ? 0 : m_Current->Radios.front().first;
            Fill(*m_Current);
            SendMessageW(m_hDlg, TDM_NAVIGATE_PAGE, 0, reinterpret_cast<LPARAM>(&m_Current->Cfg));
        }

        static HRESULT CALLBACK Callback(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, LONG_PTR lpRef)
        {
            CWizard* pThis = reinterpret_cast<CWizard*>(lpRef);
            pThis->m_hDlg = hWnd;
            switch (uMsg)
            {
            case TDN_CREATED:
            case TDN_NAVIGATED:
                pThis->m_bVerify = pThis->m_Current->bVerifyChecked;
                if (pThis->m_Current->bProgress)
                {
                    SendMessageW(hWnd, TDM_SET_PROGRESS_BAR_RANGE, 0, MAKELPARAM(0, 100));
                    if (pThis->m_bPreview)
                        SendMessageW(hWnd, TDM_SET_PROGRESS_BAR_POS, 45, 0);
                }
                return S_OK;
            case TDN_VERIFICATION_CLICKED:
                pThis->m_bVerify = wParam != 0;
                return S_OK;
            case TDN_RADIO_BUTTON_CLICKED:
                pThis->m_iRadio = static_cast<int>(wParam);
                return S_OK;
            case TDN_HYPERLINK_CLICKED:
                if (!pThis->m_bPreview)
                    pThis->OnAction(static_cast<Action>(_wtoi(reinterpret_cast<const wchar_t*>(lParam))));
                return S_OK;
            case TDN_TIMER:
                pThis->OnTimer();
                return S_OK;
            case TDN_BUTTON_CLICKED:
                return pThis->OnButton(static_cast<int>(wParam));
            default:
                return S_OK;
            }
        }

        void OnTimer()
        {
            if (!m_Current->bProgress || m_bPreview)
                return;
            const int iPercent = m_Percent;
            SendMessageW(m_hDlg, TDM_SET_PROGRESS_BAR_POS, static_cast<WPARAM>(iPercent), 0);
            {
                std::lock_guard<std::mutex> Lock(m_Mutex);
                if (m_sStep != m_sShownStep)
                {
                    m_sShownStep = m_sStep;
                    SendMessageW(m_hDlg, TDM_SET_ELEMENT_TEXT, TDE_CONTENT, reinterpret_cast<LPARAM>(m_sShownStep.c_str()));
                }
            }
            SendMessageW(m_hDlg, TDM_ENABLE_BUTTON, IDCANCEL, iPercent < kInstallDonePercent && !m_bCancel);
            if (m_bDone)
                Navigate(WorkFinished());
        }

        //Returns S_FALSE to keep the dialog open, S_OK to let it close.
        HRESULT OnButton(int iId)
        {
            if (m_bPreview)
                return S_OK;
            //Only the page's own buttons count; the window's close box arrives as IDCANCEL.
            const bool bOnPage = iId == IDCANCEL || std::any_of(m_Current->Buttons.begin(), m_Current->Buttons.end(),
                                                                [iId](const std::pair<int, std::wstring>& B) { return B.first == iId; });
            if (!bOnPage)
                return S_FALSE;
            if (m_Current->bProgress)
            {
                //Cancel works while building; once files are being copied, the install finishes.
                if (iId == IDCANCEL && m_Percent < kInstallDonePercent)
                {
                    m_bCancel = true;
                    SendMessageW(m_hDlg, TDM_SET_ELEMENT_TEXT, TDE_CONTENT, reinterpret_cast<LPARAM>(L"Cancelling"));
                }
                return S_FALSE;
            }
            switch (iId)
            {
            case IDCANCEL:
            case kClose:
                return S_OK;
            case kNext:
            {
                const size_t Index = static_cast<size_t>(m_iRadio - 3000);
                if (Index < m_Games.size())
                    m_sGame = m_Games[Index].sPath;
                Navigate(AfterGameChosen());
                return S_FALSE;
            }
            case kChooseOther:
                OnAction(Action::ChooseFolder);
                return S_FALSE;
            case kUpdate:
                Navigate(CheckAndShow());
                return S_FALSE;
            case kUninstallStart:
                Navigate(UninstallConfirm());
                return S_FALSE;
            case kUninstallConfirm:
            {
                if (SetupInstall::GameRunning(m_sGame))
                {
                    Navigate(Finding(Id::GameRunning));
                    m_bUninstalling = true;
                    return S_FALSE;
                }
                m_Opt.bRemoveSettings = m_bVerify;
                const SetupInstall::Result R = SetupInstall::Uninstall(m_sGame, m_Opt, m_Report);
                m_sRemoveOnExit = R.sRemoveOnExit;
                SaveReport();
                Navigate(UninstallDone(R));
                return S_FALSE;
            }
            case kPlay:
                if (!SetupInstall::Launch(SetupInstall::LauncherPath(m_sGame, m_P)))
                    OnAction(Action::OpenGameFolder);
                return S_OK;
            case kOpenDownloads:
                Open(kszDownloadsUrl);
                return S_FALSE;
            default:
                break;
            }
            if (iId >= 1000 && iId < 2000)
                return OnAction(static_cast<Action>(iId - 1000));
            return S_OK;
        }

        HRESULT OnAction(Action e)
        {
            switch (e)
            {
            case Action::Install:
                m_Opt.bDesktopShortcut = m_bVerify;
                Navigate(Working());
                StartWork();
                return S_FALSE;
            case Action::TryAgain:
            {
                //Check again first: a stop that appeared since (the game started, say) is shown instead.
                m_Check = SetupInstall::Gather(m_P, m_sGame);
                m_Findings = SetupFindings::Evaluate(m_Check.Facts);
                for (const Id eId : m_Findings)
                {
                    if (SetupFindings::TierOf(eId) == Tier::Stop)
                    {
                        Navigate(Finding(eId));
                        return S_FALSE;
                    }
                }
                Navigate(Working());
                StartWork();
                return S_FALSE;
            }
            case Action::CheckAgain:
                if (m_bUninstalling && !SetupInstall::GameRunning(m_sGame))
                {
                    m_bUninstalling = false;
                    Navigate(UninstallConfirm());
                }
                else if (!m_bUninstalling)
                {
                    Navigate(m_sGame.empty() ? Finding(Id::GameNotFound) : CheckAndShow());
                }
                return S_FALSE;
            case Action::ChooseFolder:
            {
                const std::wstring sPicked = PickFolder();
                if (sPicked.empty())
                    return S_FALSE;
                for (const std::wstring& s : GameLocator::PickedCandidates(sPicked))
                {
                    if (SetupInstall::Probe(s).bHasGame)
                    {
                        m_sGame = SetupInstall::Probe(s).sPath;
                        Navigate(AfterGameChosen());
                        return S_FALSE;
                    }
                }
                m_sGame.clear();
                Navigate(Finding(Id::GameNotFound));
                return S_FALSE;
            }
            case Action::OpenCommunityUpdatePage:
                Open(SetupEngine::Utf8ToWide(PayloadArchive::Meta(m_P.A, "url_community_update")));
                return S_FALSE;
            case Action::ContinueWithPermission:
                return RestartElevated() ? S_OK : S_FALSE;
            case Action::GetVcRuntime:
                Open(kszVcRuntimeUrl);
                return S_FALSE;
            case Action::SeeSupportedVersions:
                Open(SetupEngine::Utf8ToWide(PayloadArchive::Meta(m_P.A, "url_supported")));
                return S_FALSE;
            case Action::ReportProblem:
                ReportProblem();
                return S_FALSE;
            case Action::OpenGameFolder:
                Open(m_sGame + L"\\System");
                return S_FALSE;
            case Action::Cancel:
                return S_OK;
            }
            return S_FALSE;
        }

        //------------------------------------------------------------ actions

        void Open(const std::wstring& sTarget)
        {
            ShellExecuteW(m_hDlg, L"open", sTarget.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }

        std::wstring PickFolder()
        {
            std::wstring sPicked;
            IFileOpenDialog* pDlg = nullptr;
            if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pDlg))))
                return sPicked;
            DWORD dwOptions = 0;
            pDlg->GetOptions(&dwOptions);
            pDlg->SetOptions(dwOptions | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
            pDlg->SetTitle(L"Choose the Deus Ex folder");
            IShellItem* pItem = nullptr;
            if (SUCCEEDED(pDlg->Show(m_hDlg)) && SUCCEEDED(pDlg->GetResult(&pItem)))
            {
                PWSTR psz = nullptr;
                if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &psz)))
                {
                    sPicked = psz;
                    CoTaskMemFree(psz);
                }
                pItem->Release();
            }
            pDlg->Release();
            return sPicked;
        }

        bool RestartElevated()
        {
            std::wstring sArgs = L"/game \"" + m_sGame + L"\"";
            if (!m_sPayloadFile.empty())
                sArgs += L" /payload \"" + m_sPayloadFile + L"\"";
            const std::wstring sExe = OwnPath();
            SHELLEXECUTEINFOW Sei = {};
            Sei.cbSize = sizeof(Sei);
            Sei.hwnd = m_hDlg;
            Sei.lpVerb = L"runas";
            Sei.lpFile = sExe.c_str();
            Sei.lpParameters = sArgs.c_str();
            Sei.nShow = SW_SHOWNORMAL;
            return ShellExecuteExW(&Sei) != FALSE; //declining the prompt leaves this window open
        }

        void SaveReport()
        {
            const std::wstring sPath = SetupInstall::ReportPath();
            if (!sPath.empty() && SetupEngine::MakeDirs(Parent(sPath)))
                m_Report.Save(sPath);
        }

        void ReportProblem()
        {
            SaveReport();
            Open(SetupEngine::Utf8ToWide(PayloadArchive::Meta(m_P.A, "url_issues")));
            PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(SetupInstall::ReportPath().c_str());
            if (pidl)
            {
                SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
                ILFree(pidl);
            }
        }

        //------------------------------------------------------------ helpers

        std::string Version() const { return PayloadArchive::Meta(m_P.A, "version"); }

        std::wstring Details() const
        {
            std::wstring s = L"Overhaul version " + SetupEngine::Utf8ToWide(Version());
            if (!m_sGame.empty())
                s += L"\nGame folder: " + m_sGame;
            if (!m_Check.Source.sPath.empty())
                s += L"\nTranscended: " + m_Check.Source.sPath + (m_Check.Source.bTested ? L" (the tested version)" : L" (a different version)");
            const std::wstring sReport = SetupInstall::ReportPath();
            if (!sReport.empty())
                s += L"\nReport: " + sReport;
            return s;
        }

        bool HasArg(const wchar_t* pszName) const
        {
            for (const std::wstring& s : m_Args)
                if (_wcsicmp(s.c_str(), pszName) == 0)
                    return true;
            return false;
        }

        std::wstring Arg(const wchar_t* pszName) const
        {
            for (size_t i = 0; i + 1 < m_Args.size(); ++i)
                if (_wcsicmp(m_Args[i].c_str(), pszName) == 0)
                    return m_Args[i + 1];
            return std::wstring();
        }

        HINSTANCE m_hInstance;
        std::vector<std::wstring> m_Args;
        std::wstring m_sPayloadFile;
        SetupEngine::Payload m_P;
        SetupEngine::CReport m_Report;
        bool m_bPreview = false;
        int m_iExit = 0;

        std::wstring m_sGame;
        std::string m_sInstalled;
        std::vector<GameLocator::Candidate> m_Games;
        SetupInstall::Check m_Check;
        std::vector<Id> m_Findings;
        Id m_eShown = Id::Count;
        SetupInstall::Options m_Opt;
        bool m_bUninstalling = false;
        std::wstring m_sRemoveOnExit;

        std::thread m_Worker;
        std::atomic<int> m_Percent{0};
        std::atomic<bool> m_bDone{false};
        std::atomic<bool> m_bCancel{false};
        std::mutex m_Mutex;
        std::wstring m_sStep, m_sShownStep;
        SetupEngine::BuildResult m_Build;
        SetupInstall::Result m_Result;
        bool m_bInstalled = false;

        HWND m_hDlg = nullptr;
        std::unique_ptr<CPage> m_Current, m_Previous;
        bool m_bVerify = false;
        int m_iRadio = 0;
    };
}

namespace SetupUi
{
    int Run(HINSTANCE hInstance, const std::vector<std::wstring>& Args, const std::wstring& sPayloadFile)
    {
        //Never hold the game folder open as the current folder: uninstall removes Setup's own folder.
        wchar_t szTemp[MAX_PATH] = {};
        if (GetTempPathW(MAX_PATH, szTemp))
            SetCurrentDirectoryW(szTemp);
        const HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        INITCOMMONCONTROLSEX Icc = {sizeof(Icc), ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS};
        InitCommonControlsEx(&Icc);
        int iExit = 0;
        {
            CWizard Wizard(hInstance, Args, sPayloadFile);
            iExit = Wizard.Run();
        }
        if (SUCCEEDED(hrCom))
            CoUninitialize();
        return iExit;
    }
}
