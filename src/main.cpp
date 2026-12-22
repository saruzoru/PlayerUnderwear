// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Saruzoru

#include "OStimCompat.h"
#include "Settings.h"
#include "UnderwearManager.h"

#include <ShlObj.h>
#include <Windows.h>
#include <combaseapi.h>

namespace
{
    std::optional<std::filesystem::path> ResolveLogDirectory()
    {
        PWSTR                                              buffer = nullptr;
        const HRESULT                                      hr = SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &buffer);
        std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> knownPath(buffer, CoTaskMemFree);
        if (SUCCEEDED(hr) && knownPath) {
            std::filesystem::path path = knownPath.get();
            path /= "My Games";
            std::error_code ec;
            path /= std::filesystem::exists("steam_api64.dll", ec) ? "Skyrim Special Edition" : "Skyrim Special Edition GOG";
            path /= "SKSE";
            return path;
        }
        return SKSE::log::log_directory();
    }

    void InitLog()
    {
        auto path = ResolveLogDirectory();
        if (!path) {
            return;
        }
        std::error_code ec;
        std::filesystem::create_directories(*path, ec);
        *path /= "PlayerUnderwear.log";
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
        auto logger = std::make_shared<spdlog::logger>("PlayerUnderwear", std::move(sink));
        logger->set_level(spdlog::level::info);
        logger->flush_on(spdlog::level::info);
        logger->set_pattern("[%H:%M:%S.%e] [%l] %v");
        spdlog::set_default_logger(std::move(logger));
    }
}

SKSEPluginInfo(
    .Version = { 1, 0, 0, 0 },
    .Name = "PlayerUnderwear",
    .Author = "Saruzoru",
    .StructCompatibility = SKSE::StructCompatibility::Independent,
    .RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary
)

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const SKSE::LoadInterface* a_skse)
{
    if (!a_skse) {
        return false;
    }
    SKSE::Init(a_skse);
    InitLog();
    if (REL::Module::IsVR()) {
        SKSE::log::error("PlayerUnderwear: Skyrim VR is not supported.");
        return false;
    }

    SKSE::log::info("PlayerUnderwear 1.0.0 loaded, game {} [{}].",
        a_skse->RuntimeVersion().string(),
        REL::Module::IsAE() ? "AE" : "SE");

    SKSE::GetMessagingInterface()->RegisterListener([](SKSE::MessagingInterface::Message* a_msg) {
        switch (a_msg->type) {
        case SKSE::MessagingInterface::kPostPostLoad:
            PUW::OStimCompat::Init();
            break;
        case SKSE::MessagingInterface::kDataLoaded:
            PUW::Settings::Load();
            PUW::OStimCompat::Init();
            PUW::UnderwearManager::Init();
            break;
        case SKSE::MessagingInterface::kPostLoadGame:
        case SKSE::MessagingInterface::kNewGame:
            PUW::UnderwearManager::OnGameLoaded();
            break;
        default:
            break;
        }
    });

    return true;
}
