// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Saruzoru

#include "Settings.h"

namespace PUW
{
    namespace
    {
        Settings g_settings{};

        std::string Trim(std::string_view a_sv)
        {
            const auto first = a_sv.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos) {
                return {};
            }
            const auto last = a_sv.find_last_not_of(" \t\r\n");
            return std::string(a_sv.substr(first, last - first + 1));
        }

        std::string ToLower(std::string_view a_sv)
        {
            std::string out(a_sv);
            std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return out;
        }

        bool ParseBool(std::string_view a_val)
        {
            const auto v = ToLower(Trim(a_val));
            return v == "1" || v == "true" || v == "yes" || v == "on";
        }

        UnderwearColor ParseColor(std::string_view a_val)
        {
            const auto v = ToLower(Trim(a_val));
            if (v == "blue") {
                return UnderwearColor::kBlue;
            }
            if (v == "green") {
                return UnderwearColor::kGreen;
            }
            if (v == "red") {
                return UnderwearColor::kRed;
            }
            return UnderwearColor::kDefault;
        }

        std::optional<FormRef> ParseFormRef(std::string_view a_val)
        {
            const auto sep = a_val.find('|');
            if (sep == std::string_view::npos) {
                return std::nullopt;
            }
            const auto plugin = Trim(a_val.substr(0, sep));
            auto       idStr = Trim(a_val.substr(sep + 1));
            if (plugin.empty() || idStr.empty()) {
                return std::nullopt;
            }
            if (idStr.rfind("0x", 0) == 0 || idStr.rfind("0X", 0) == 0) {
                idStr = idStr.substr(2);
            }
            try {
                const auto id = static_cast<RE::FormID>(std::stoul(idStr, nullptr, 16));
                return FormRef{ plugin, id };
            } catch (...) {
                return std::nullopt;
            }
        }

        void SetDefaultBathingEntries(Settings& a_out)
        {
            a_out.bathingFormLists.push_back({ "Dirt and Blood - Dynamic Visuals.esp", 0xDC4 });
            a_out.bathingSpells.push_back({ "Dirt and Blood - Dynamic Visuals.esp", 0x800 });
        }
    }

    void Settings::Load()
    {
        Settings parsed{};

        const std::filesystem::path iniPath{ R"(Data\SKSE\Plugins\PlayerUnderwear.ini)" };
        std::ifstream               file(iniPath);
        if (!file.is_open()) {
            SKSE::log::info("PlayerUnderwear.ini not found; using defaults.");
            SetDefaultBathingEntries(parsed);
            g_settings = std::move(parsed);
            return;
        }

        bool        sawBathingSection = false;
        std::string section;
        std::string line;
        while (std::getline(file, line)) {
            const auto semi = line.find(';');
            const auto hash = line.find('#');
            const auto cut = std::min(semi, hash);
            if (cut != std::string::npos) {
                line.resize(cut);
            }
            const auto clean = Trim(line);
            if (clean.empty()) {
                continue;
            }
            if (clean.front() == '[' && clean.back() == ']') {
                section = ToLower(Trim(std::string_view(clean).substr(1, clean.size() - 2)));
                if (section == "bathing") {
                    sawBathingSection = true;
                }
                continue;
            }

            const auto eq = clean.find('=');
            if (eq == std::string::npos) {
                continue;
            }
            const auto key = ToLower(Trim(std::string_view(clean).substr(0, eq)));
            const auto val = Trim(std::string_view(clean).substr(eq + 1));

            if (section == "general") {
                if (key == "color") {
                    parsed.color = ParseColor(val);
                } else if (key == "dropblockedmessage") {
                    parsed.dropBlockedMessage = val;
                } else if (key == "debug") {
                    parsed.debug = ParseBool(val);
                }
            } else if (section == "bathing") {
                if (auto ref = ParseFormRef(val)) {
                    if (key == "formlist") {
                        parsed.bathingFormLists.push_back(std::move(*ref));
                    } else if (key == "spell") {
                        parsed.bathingSpells.push_back(std::move(*ref));
                    } else if (key == "faction") {
                        parsed.bathingFactions.push_back(std::move(*ref));
                    }
                } else {
                    SKSE::log::warn("Ignoring malformed [Bathing] entry: {}", clean);
                }
            }
        }

        if (!sawBathingSection) {
            SetDefaultBathingEntries(parsed);
        }

        if (parsed.debug) {
            spdlog::set_level(spdlog::level::debug);
            spdlog::flush_on(spdlog::level::debug);
            SKSE::log::debug("Debug logging enabled.");
        }

        g_settings = std::move(parsed);
        SKSE::log::info("Loaded settings: color={}, bathingFormLists={}, bathingSpells={}, bathingFactions={}",
            static_cast<int>(g_settings.color),
            g_settings.bathingFormLists.size(),
            g_settings.bathingSpells.size(),
            g_settings.bathingFactions.size());
    }

    const Settings& Settings::Get()
    {
        return g_settings;
    }
}
