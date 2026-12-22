// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Saruzoru

#pragma once

namespace PUW
{
    struct FormRef
    {
        std::string  plugin;
        RE::FormID   localID{ 0 };
    };

    enum class UnderwearColor : std::uint8_t
    {
        kDefault = 0,
        kBlue,
        kGreen,
        kRed
    };

    struct Settings
    {
        UnderwearColor       color{ UnderwearColor::kDefault };
        std::string          dropBlockedMessage{ "You cannot drop your underwear." };
        bool                 debug{ false };
        std::vector<FormRef> bathingFormLists;
        std::vector<FormRef> bathingSpells;
        std::vector<FormRef> bathingFactions;

        static void Load();
        static const Settings& Get();
    };
}
