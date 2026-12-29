#include "QCoDexConnectCommandlet.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "DesktopPlatformModule.h"
#include "IDesktopPlatform.h"
#include "ToolMenus.h"
#include "Containers/Ticker.h"
#include "Windows/WindowsHWrapper.h"
#include "Misc/MessageDialog.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/Paths.h"
#include "Algo/AllOf.h"

namespace {
    /// @brief 仅在编辑器主线程轮询本机管道。每次提交必须与本连接上一次握手完全一致。
    class FLiveSession {
    public:
        ~FLiveSession() {
            Close();
        }
        void Close() {
            if (Pipe != INVALID_HANDLE_VALUE) {
                CloseHandle(Pipe);
                Pipe = INVALID_HANDLE_VALUE;
            }
            Connected = false;
            Pending.Reset();
        }
        bool Open(const FString &folder, const FString &destination) {
            Directory = FPaths::ConvertRelativePathToFull(folder);
            FPaths::NormalizeDirectoryName(Directory);
            Target = destination;
            BY_HANDLE_FILE_INFORMATION info{};
            auto handle = CreateFileW(*Directory,
                FILE_READ_ATTRIBUTES,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr,
                OPEN_EXISTING,
                FILE_FLAG_BACKUP_SEMANTICS,
                nullptr);
            if (handle == INVALID_HANDLE_VALUE) {
                return false;
            }
            const bool found = GetFileInformationByHandle(handle, &info);
            CloseHandle(handle);
            if (!found) {
                return false;
            }
            auto name = FString::Printf(TEXT("\\\\.\\pipe\\QCoDex.v1.qcue.%u.%u.%u"),
                info.dwVolumeSerialNumber,
                info.nFileIndexHigh,
                info.nFileIndexLow);
            Pipe = CreateNamedPipeW(*name,
                PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
                PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS,
                1,
                16384,
                16384,
                0,
                nullptr);
            return Pipe != INVALID_HANDLE_VALUE;
        }
        bool Poll(float) {
            if (!Connected) {
                if (!ConnectNamedPipe(Pipe, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) {
                    if (GetLastError() != ERROR_PIPE_LISTENING) {
                        DisconnectNamedPipe(Pipe);
                    }
                    return true;
                }
                Connected = true;
                LastActivity = FPlatformTime::Seconds();
            }
            DWORD size = 0;
            if (!PeekNamedPipe(Pipe, nullptr, 0, nullptr, &size, nullptr) ||
                FPlatformTime::Seconds() - LastActivity > 30) {
                DisconnectNamedPipe(Pipe);
                Connected = false;
                Pending.Reset();
                return true;
            }
            if (!size) {
                return true;
            }
            char buffer[16385];
            if (!ReadFile(Pipe, buffer, 16384, &size, nullptr)) {
                LastActivity = 0;
                return true;
            }
            buffer[size] = 0;
            FString input = UTF8_TO_TCHAR(buffer);
            TSharedPtr<FJsonObject> request;
            FString action, id, file, revision, message;
            FString state = TEXT("error");
            if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(input), request) && request &&
                request->TryGetStringField(TEXT("action"), action) && request->TryGetStringField(TEXT("id"), id) &&
                request->TryGetStringField(TEXT("file"), file) &&
                request->TryGetStringField(TEXT("revision"), revision) && id.Len() == 32 && revision.Len() == 64 &&
                ValidPath(file)) {
                if (action == TEXT("offer")) {
                    Pending = id + revision + file;
                    state = TEXT("ready");
                } else if (action == TEXT("apply") && Pending == id + revision + file) {
                    Pending.Reset();
                    state = QCoDex::Apply(Directory / file, Target, revision, message);
                    UE_LOG(LogTemp, Display, TEXT("QCoDex Live %s: %s"), *state, *message);
                }
            }
            auto result = MakeShared<FJsonObject>();
            result->SetStringField(TEXT("id"), id);
            result->SetStringField(TEXT("revision"), revision);
            result->SetStringField(TEXT("state"), state);
            result->SetStringField(TEXT("project"), FString(FApp::GetProjectName()) + TEXT(":") + Target);
            result->SetStringField(TEXT("message"), message.Left(1024));
            result->SetBoolField(
                TEXT("saved"), state == TEXT("created") || state == TEXT("updated") || state == TEXT("unchanged"));
            FString json;
            FJsonSerializer::Serialize(result, TJsonWriterFactory<>::Create(&json));
            FTCHARToUTF8 bytes(*json);
            LastActivity = FPlatformTime::Seconds();
            if (bytes.Length() > 16384 || !WriteFile(Pipe, bytes.Get(), bytes.Length(), &size, nullptr)) {
                LastActivity = 0;
            }
            return true;
        }
        double LastActivity = FPlatformTime::Seconds();

    private:
        bool ValidPath(const FString &file) const {
            FString stage, name;
            if (!file.Split(TEXT("/"), &stage, &name) || !stage.RemoveFromStart(TEXT(".qcodex-staging-")) ||
                stage.Len() != 32 ||
                !Algo::AllOf(stage,
                    [](TCHAR c) {
                return FChar::IsHexDigit(c);
            }) ||
                name.Contains(TEXT("/")) || name.Contains(TEXT("\\")) || name.Contains(TEXT(":")) ||
                !name.EndsWith(TEXT(".qcue"))) {
                return false;
            }
            const auto path = Directory / file;
            return !(GetFileAttributesW(*FPaths::GetPath(path)) & FILE_ATTRIBUTE_REPARSE_POINT) &&
                !(GetFileAttributesW(*path) & FILE_ATTRIBUTE_REPARSE_POINT);
        }
        HANDLE Pipe = INVALID_HANDLE_VALUE;
        FString Directory, Target, Pending;
        bool Connected = false;
    };
}

UQCoDexConnectCommandlet::UQCoDexConnectCommandlet() {
    IsClient = false;
    IsEditor = true;
    IsServer = false;
    LogToConsole = true;
}

int32 UQCoDexConnectCommandlet::Main(const FString &params) {
    FString file, destination, message;
    if (FParse::Value(*params, TEXT("LiveFolder="), file) &&
        FParse::Value(*params, TEXT("Destination="), destination)) {
        FLiveSession session;
        if (!session.Open(file, destination)) {
            UE_LOG(LogTemp, Error, TEXT("Cannot start QCoDex Live Connect"));
            return 1;
        }
        int32 idle = 300;
        FParse::Value(*params, TEXT("IdleSeconds="), idle);
        UE_LOG(LogTemp, Display, TEXT("QCoDex Live ready"));
        while (!IsEngineExitRequested() && FPlatformTime::Seconds() - session.LastActivity < FMath::Max(1, idle)) {
            session.Poll(0);
            FPlatformProcess::Sleep(0.05f);
        }
        return 0;
    }
    if (!FParse::Value(*params, TEXT("Input="), file) || !FParse::Value(*params, TEXT("Destination="), destination)) {
        UE_LOG(LogTemp, Error, TEXT("Expected -Input=<file.qcue> -Destination=/Game/<folder>"));
        return 1;
    }
    if (!QCoDex::Import(file, destination, message)) {
        UE_LOG(LogTemp, Error, TEXT("QCoDex Connect: %s"), *message);
        return 1;
    }
    UE_LOG(LogTemp, Display, TEXT("QCoDex Connect: %s"), *message);
    return 0;
}

class FQCoDexConnectModule final : public IModuleInterface {
public:
    void StartupModule() override {
        if (!IsRunningCommandlet()) {
            UToolMenus::RegisterStartupCallback(
                FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FQCoDexConnectModule::RegisterMenu));
        }
    }
    void ShutdownModule() override {
        FTSTicker::GetCoreTicker().RemoveTicker(timer);
        FTSTicker::GetCoreTicker().RemoveTicker(liveTimer);
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
    }

private:
    void RegisterMenu() {
        FToolMenuOwnerScoped owner(this);
        auto &section =
            UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"))->FindOrAddSection(TEXT("QCoDex"));
        section.AddMenuEntry(TEXT("QCoDexConnect"),
            FText::FromString(TEXT("QCoDex Connect...")),
            FText::FromString(TEXT("Import a trusted QCoDex delivery into the current Content Browser folder")),
            FSlateIcon(),
            FUIAction(FExecuteAction::CreateStatic(&Receive)));
        section.AddMenuEntry(TEXT("QCoDexLive"),
            FText::FromString(TEXT("QCoDex Live Connect / Disconnect...")),
            FText::FromString(TEXT("Receive updates and save managed assets in the selected Content Browser folder")),
            FSlateIcon(),
            FUIAction(FExecuteAction::CreateRaw(this, &FQCoDexConnectModule::Live)));
        section.AddMenuEntry(TEXT("QCoDexWait"),
            FText::FromString(TEXT("QCoDex Connect: Wait / Stop...")),
            FText::FromString(TEXT("Wait for one new delivery in a trusted directory. Click again to stop.")),
            FSlateIcon(),
            FUIAction(FExecuteAction::CreateRaw(this, &FQCoDexConnectModule::Wait)));
    }
    FLiveSession session;
    FTSTicker::FDelegateHandle liveTimer;
    void Live() {
        if (liveTimer.IsValid()) {
            FTSTicker::GetCoreTicker().RemoveTicker(liveTimer);
            liveTimer.Reset();
            session.Close();
            FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(TEXT("QCoDex Live disconnected")));
            return;
        }
        auto *desktop = FDesktopPlatformModule::Get();
        FString directory;
        const auto destination = Destination();
        if (desktop &&
            desktop->OpenDirectoryDialog(
                nullptr, TEXT("Trusted QCoDex Live folder. Auto-save under ") + destination, TEXT(""), directory)) {
            if (session.Open(directory, destination)) {
                liveTimer = FTSTicker::GetCoreTicker().AddTicker(
                    FTickerDelegate::CreateRaw(&session, &FLiveSession::Poll), 0.1f);
            } else {
                FMessageDialog::Open(
                    EAppMsgType::Ok, FText::FromString(TEXT("Cannot connect. Check directory and other receivers.")));
            }
        }
    }
    FTSTicker::FDelegateHandle timer;
    FString folder;
    FString target;
    TMap<FString, FDateTime> existing;

    static FString Destination() {
        return FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser")
            .Get()
            .GetCurrentPath()
            .GetInternalPathString();
    }
    static void ImportFile(const FString &file, const FString &destination) {
        FString message;
        const bool ok = QCoDex::Import(file, destination, message);
        FMessageDialog::Open(
            EAppMsgType::Ok, FText::FromString((ok ? TEXT("Saved: ") : TEXT("Import failed: ")) + message));
    }
    static void Receive() {
        const auto destination = Destination();
        TArray<FString> paths;
        auto *desktop = FDesktopPlatformModule::Get();
        if (!desktop ||
            !desktop->OpenFileDialog(
                nullptr, TEXT("QCoDex Connect"), TEXT(""), TEXT(""), TEXT("QCoDex|*.qcue;*.qcmap"), 0, paths) ||
            paths.IsEmpty()) {
            return;
        }
        ImportFile(paths[0], destination);
    }
    TMap<FString, FDateTime> Snapshot() const {
        TArray<FString> entries;
        IFileManager::Get().FindFiles(entries, *(folder / TEXT("*.qcue")), true, false);
        TMap<FString, FDateTime> files;
        for (const auto &name : entries) {
            const auto path = folder / name;
            files.Add(path, IFileManager::Get().GetTimeStamp(*path));
        }
        return files;
    }
    void Wait() {
        if (timer.IsValid()) {
            FTSTicker::GetCoreTicker().RemoveTicker(timer);
            timer.Reset();
            FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(TEXT("QCoDex Connect stopped.")));
            return;
        }
        target = Destination();
        auto *desktop = FDesktopPlatformModule::Get();
        if (!desktop ||
            !desktop->OpenDirectoryDialog(
                nullptr, TEXT("Trusted QCoDex folder. Save next delivery under ") + target, TEXT(""), folder)) {
            return;
        }
        existing = Snapshot();
        timer =
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FQCoDexConnectModule::Poll), 1.f);
    }
    /// @brief 与 QCoDex 输出目录互斥锁共用首字节。只在本次接收中处理一份完整交付。
    bool Poll(float) {
        const auto lock = folder / TEXT(".qcodex-export.lock");
        HANDLE handle = CreateFileW(*lock,
            GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            return true;
        }
        OVERLAPPED offset{};
        if (!LockFileEx(handle, LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &offset)) {
            CloseHandle(handle);
            return true;
        }
        TArray<FString> changed;
        for (const auto &file : Snapshot()) {
            if (!existing.Contains(file.Key) || existing[file.Key] != file.Value) {
                changed.Add(file.Key);
            }
        }
        UnlockFileEx(handle, 0, 1, 0, &offset);
        CloseHandle(handle);
        if (changed.IsEmpty()) {
            return true;
        }
        timer.Reset();
        if (changed.Num() == 1) {
            ImportFile(changed[0], target);
        } else {
            FMessageDialog::Open(
                EAppMsgType::Ok, FText::FromString(TEXT("Multiple deliveries. Select one with QCoDex Connect.")));
        }
        return false;
    }
};
IMPLEMENT_MODULE(FQCoDexConnectModule, QCoDexConnect)
