// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Saruzoru

#include "UnderwearManager.h"

#include "OStimCompat.h"
#include "Settings.h"

namespace PUW::UnderwearManager
{
    namespace
    {
        constexpr std::string_view kPluginName{ "PlayerUnderwear.esp"sv };
        constexpr RE::FormID       kArmoUnderwearID{ 0x830 };
        constexpr RE::FormID       kArmaUnderwearID{ 0x820 };

        constexpr RE::FormID kTexDefaultFID{ 0x810 };
        constexpr RE::FormID kTexDefaultMID{ 0x811 };
        constexpr RE::FormID kTexBlueFID{ 0x812 };
        constexpr RE::FormID kTexBlueMID{ 0x813 };
        constexpr RE::FormID kTexGreenFID{ 0x814 };
        constexpr RE::FormID kTexGreenMID{ 0x815 };
        constexpr RE::FormID kTexRedFID{ 0x816 };
        constexpr RE::FormID kTexRedMID{ 0x817 };

        constexpr auto kBodySlot{ RE::BGSBipedObjectForm::BipedObjectSlot::kBody };
        constexpr auto kSlot52{ RE::BGSBipedObjectForm::BipedObjectSlot::kModPelvisSecondary };

        RE::TESObjectARMO* g_underwearArmo{ nullptr };
        RE::TESObjectARMA* g_underwearArma{ nullptr };

        std::vector<RE::BGSListForm*> g_bathingFormLists;
        std::vector<RE::SpellItem*>   g_bathingSpells;
        std::vector<RE::TESFaction*>  g_bathingFactions;

        std::atomic<bool> g_allowInternalRemove{ false };
        std::atomic<bool> g_pendingEquipCheck{ false };
        std::atomic<bool> g_pendingCleanupCheck{ false };
        std::atomic<bool> g_slot52Applied{ false };

        struct ScopedAllowRemove
        {
            bool prev;
            ScopedAllowRemove() noexcept : prev(g_allowInternalRemove.exchange(true)) {}
            ~ScopedAllowRemove() noexcept { g_allowInternalRemove.store(prev); }
            ScopedAllowRemove(const ScopedAllowRemove&) = delete;
            ScopedAllowRemove& operator=(const ScopedAllowRemove&) = delete;
        };

        bool ResourceExists(std::string_view a_prefix, std::string_view a_relPath)
        {
            if (a_relPath.empty()) {
                return false;
            }
            std::string path;
            std::string lower(a_relPath);
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            if (lower.rfind(a_prefix, 0) == 0) {
                path = a_relPath;
            } else {
                path.reserve(a_prefix.size() + a_relPath.size());
                path.append(a_prefix);
                path.append(a_relPath);
            }
            RE::BSResourceNiBinaryStream stream(path);
            return stream.good();
        }

        void EnsureSlot52OnUnderwear()
        {
            if (!g_underwearArmo) {
                return;
            }
            if (!g_underwearArmo->HasPartOf(kSlot52)) {
                g_underwearArmo->bipedModelData.bipedObjectSlots.set(kSlot52);
            }
        }

        void PopulateNpcRaces()
        {
            if (!g_underwearArma) {
                return;
            }
            auto* handler = RE::TESDataHandler::GetSingleton();
            if (!handler) {
                return;
            }

            std::size_t added = 0;
            for (auto* race : handler->GetFormArray<RE::TESRace>()) {
                if (!race || race->IsChildRace() || !race->HasKeywordString("ActorTypeNPC"sv)) {
                    continue;
                }
                if (const auto* edid = race->GetFormEditorID(); edid && std::strcmp(edid, "ManakinRace") == 0) {
                    continue;
                }
                if (race == g_underwearArma->race) {
                    continue;
                }
                bool present = false;
                for (auto* existing : g_underwearArma->additionalRaces) {
                    if (existing == race) {
                        present = true;
                        break;
                    }
                }
                if (!present) {
                    g_underwearArma->additionalRaces.push_back(race);
                    ++added;
                }
            }
            SKSE::log::info("Added {} NPC races to PUW_PlayerUnderwearAA.", added);
        }

        void ApplyTngCoveringKeyword()
        {
            if (!g_underwearArmo) {
                return;
            }
            auto* handler = RE::TESDataHandler::GetSingleton();
            if (!handler) {
                return;
            }

            RE::BGSKeyword* tngCovering = nullptr;
            if (handler->LookupModByName("TheNewGentleman.esp"sv)) {
                tngCovering = handler->LookupForm<RE::BGSKeyword>(0xFFD, "TheNewGentleman.esp"sv);
            }
            if (!tngCovering) {
                tngCovering = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("TNG_Covering"sv);
            }
            if (tngCovering) {
                if (!g_underwearArmo->HasKeyword(tngCovering)) {
                    g_underwearArmo->AddKeyword(tngCovering);
                }
                SKSE::log::info("Applied TNG_Covering ({:#x}) to PUW_PlayerUnderwear.", tngCovering->GetFormID());
            } else {
                SKSE::log::info("TNG_Covering keyword not found; Slot 52 runtime masking will still hide genitals.");
            }
        }

        void ConfigureVisualAssets()
        {
            if (!g_underwearArma) {
                return;
            }
            auto* handler = RE::TESDataHandler::GetSingleton();
            if (!handler) {
                return;
            }

            const auto& cfg = Settings::Get();
            RE::FormID  texFID = kTexDefaultFID;
            RE::FormID  texMID = kTexDefaultMID;
            switch (cfg.color) {
            case UnderwearColor::kBlue:
                texFID = kTexBlueFID;
                texMID = kTexBlueMID;
                break;
            case UnderwearColor::kGreen:
                texFID = kTexGreenFID;
                texMID = kTexGreenMID;
                break;
            case UnderwearColor::kRed:
                texFID = kTexRedFID;
                texMID = kTexRedMID;
                break;
            default:
                break;
            }

            auto* txstF = handler->LookupForm<RE::BGSTextureSet>(texFID, kPluginName);
            auto* txstM = handler->LookupForm<RE::BGSTextureSet>(texMID, kPluginName);

            struct SexSpec
            {
                std::size_t         sexIdx;
                const char*         label;
                const char*         fallbackMesh;
                RE::BGSTextureSet*  txst;
            };

            const SexSpec specs[2]{
                { RE::SEXES::kMale, "male", R"(Actors\Character\Character Assets\MaleBody_1.nif)", txstM },
                { RE::SEXES::kFemale, "female", R"(Actors\Character\Character Assets\FemaleBody_1.nif)", txstF },
            };

            for (const auto& spec : specs) {
                auto& model = g_underwearArma->bipedModels[spec.sexIdx];
                if (!ResourceExists("meshes\\", model.model.c_str())) {
                    SKSE::log::warn("Underwear mesh '{}' missing from VFS; falling back to '{}'.",
                        model.model.c_str(), spec.fallbackMesh);
                    model.SetModel(spec.fallbackMesh);
                    model.numAlternateTextures = 0;
                    continue;
                }

                if (!spec.txst) {
                    model.numAlternateTextures = 0;
                    continue;
                }

                const auto& diffuse = spec.txst->textures[RE::BSTextureSet::Texture::kDiffuse].textureName;
                if (ResourceExists("textures\\", diffuse.c_str())) {
                    for (std::uint32_t i = 0; i < model.numAlternateTextures; ++i) {
                        model.alternateTextures[i].textureSet = spec.txst;
                    }
                    SKSE::log::info("Applied {} underwear texture '{}' (picks up Fancy Underwear if installed).",
                        spec.label, diffuse.c_str());
                } else {
                    model.numAlternateTextures = 0;
                    SKSE::log::warn("Underwear texture '{}' missing from VFS; using NIF embedded textures for {}.",
                        diffuse.c_str(), spec.label);
                }
            }
        }

        void ResolveBathingForms()
        {
            g_bathingFormLists.clear();
            g_bathingSpells.clear();
            g_bathingFactions.clear();

            auto* handler = RE::TESDataHandler::GetSingleton();
            if (!handler) {
                return;
            }
            const auto& cfg = Settings::Get();

            for (const auto& ref : cfg.bathingFormLists) {
                if (!handler->LookupModByName(ref.plugin)) {
                    continue;
                }
                if (auto* flst = handler->LookupForm<RE::BGSListForm>(ref.localID, ref.plugin)) {
                    g_bathingFormLists.push_back(flst);
                    SKSE::log::info("Registered bathing FormList {}|{:#x} -> {:#x}.",
                        ref.plugin, ref.localID, flst->GetFormID());
                } else {
                    SKSE::log::warn("Bathing FormList {}|{:#x} not found.", ref.plugin, ref.localID);
                }
            }

            for (const auto& ref : cfg.bathingSpells) {
                if (!handler->LookupModByName(ref.plugin)) {
                    continue;
                }
                if (auto* spell = handler->LookupForm<RE::SpellItem>(ref.localID, ref.plugin)) {
                    g_bathingSpells.push_back(spell);
                    SKSE::log::info("Registered bathing Spell {}|{:#x} -> {:#x}.",
                        ref.plugin, ref.localID, spell->GetFormID());
                } else {
                    SKSE::log::warn("Bathing Spell {}|{:#x} not found.", ref.plugin, ref.localID);
                }
            }

            for (const auto& ref : cfg.bathingFactions) {
                if (!handler->LookupModByName(ref.plugin)) {
                    continue;
                }
                if (auto* fac = handler->LookupForm<RE::TESFaction>(ref.localID, ref.plugin)) {
                    g_bathingFactions.push_back(fac);
                    SKSE::log::info("Registered bathing Faction {}|{:#x} -> {:#x}.",
                        ref.plugin, ref.localID, fac->GetFormID());
                } else {
                    SKSE::log::warn("Bathing Faction {}|{:#x} not found.", ref.plugin, ref.localID);
                }
            }
        }

        bool IsPlayerBathing(RE::PlayerCharacter* a_player)
        {
            if (!a_player) {
                return false;
            }

            for (auto* flst : g_bathingFormLists) {
                if (flst && flst->HasForm(a_player)) {
                    return true;
                }
            }

            for (auto* spell : g_bathingSpells) {
                if (spell && spell->GetSpellType() == RE::MagicSystem::SpellType::kAbility && a_player->HasSpell(spell)) {
                    return true;
                }
            }

            if (!g_bathingSpells.empty()) {
                if (auto* magicTarget = a_player->AsMagicTarget()) {
                    if (auto* effects = magicTarget->GetActiveEffectList()) {
                        for (const auto* effect : *effects) {
                            if (!effect || !effect->spell || effect->flags.any(RE::ActiveEffect::Flag::kInactive)) {
                                continue;
                            }
                            for (auto* spell : g_bathingSpells) {
                                if (effect->spell == spell) {
                                    return true;
                                }
                            }
                        }
                    }
                }
            }

            for (auto* fac : g_bathingFactions) {
                if (fac && a_player->IsInFaction(fac)) {
                    return true;
                }
            }

            return false;
        }

        bool CanEquipPlayerUnderwear(RE::PlayerCharacter* a_player)
        {
            if (!a_player || !g_underwearArmo) {
                return false;
            }
            if (a_player->IsDead() || a_player->IsInKillMove()) {
                return false;
            }
            const auto* race = a_player->GetRace();
            if (!race || race->IsChildRace() || !race->HasKeywordString("ActorTypeNPC"sv)) {
                return false;
            }
            if (const auto* edid = race->GetFormEditorID(); edid && std::strcmp(edid, "ManakinRace") == 0) {
                return false;
            }
            if (IsPlayerBathing(a_player)) {
                SKSE::log::info("Skipping underwear: player is bathing.");
                return false;
            }
            if (OStimCompat::IsPlayerInOStim(a_player)) {
                SKSE::log::info("Skipping underwear: player is in OStim.");
                return false;
            }
            return true;
        }

        std::int32_t CountPlayerUnderwear(RE::PlayerCharacter* a_player)
        {
            if (!a_player || !g_underwearArmo) {
                return 0;
            }
            const auto counts = a_player->GetInventoryCounts([](RE::TESBoundObject& a_obj) {
                return &a_obj == g_underwearArmo;
            });
            const auto it = counts.find(g_underwearArmo);
            return it != counts.end() ? it->second : 0;
        }

        void RemoveAllPlayerUnderwear(RE::PlayerCharacter* a_player)
        {
            if (!a_player || !g_underwearArmo) {
                return;
            }
            const auto count = CountPlayerUnderwear(a_player);
            if (count <= 0) {
                return;
            }
            {
                ScopedAllowRemove allow;
                a_player->RemoveItem(g_underwearArmo, count, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            }
            RE::SendUIMessage::SendInventoryUpdateMessage(a_player, nullptr);
            SKSE::log::info("Removed {} pair(s) of player underwear.", count);
        }

        void EnsureSingleAndEquip(RE::PlayerCharacter* a_player)
        {
            if (!a_player || !g_underwearArmo) {
                return;
            }
            if (a_player->GetWornArmor(kBodySlot) != nullptr) {
                return;
            }
            if (!CanEquipPlayerUnderwear(a_player)) {
                return;
            }

            EnsureSlot52OnUnderwear();

            const auto count = CountPlayerUnderwear(a_player);
            if (count == 0) {
                a_player->AddObjectToContainer(g_underwearArmo, nullptr, 1, nullptr);
            } else if (count > 1) {
                ScopedAllowRemove allow;
                a_player->RemoveItem(g_underwearArmo, count - 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            }

            if (auto* equipMgr = RE::ActorEquipManager::GetSingleton()) {
                equipMgr->EquipObject(a_player, g_underwearArmo, nullptr, 1, nullptr, false, false, false, true);
            }
            RE::SendUIMessage::SendInventoryUpdateMessage(a_player, nullptr);
            SKSE::log::info("Equipped single pair of player underwear.");
        }

        void QueueEquipCheck()
        {
            if (g_pendingEquipCheck.exchange(true)) {
                return;
            }
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([]() {
                    g_pendingEquipCheck.store(false);
                    if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                        EnsureSingleAndEquip(player);
                    }
                });
            } else {
                g_pendingEquipCheck.store(false);
            }
        }

        void QueueCleanupCheck()
        {
            if (g_pendingCleanupCheck.exchange(true)) {
                return;
            }
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([]() {
                    g_pendingCleanupCheck.store(false);
                    auto* player = RE::PlayerCharacter::GetSingleton();
                    if (!player || !g_underwearArmo) {
                        return;
                    }
                    const auto* worn = player->GetWornArmor(kBodySlot);
                    if (worn && worn != g_underwearArmo) {
                        RemoveAllPlayerUnderwear(player);
                    }
                });
            } else {
                g_pendingCleanupCheck.store(false);
            }
        }

        class EquipEventSink final : public RE::BSTEventSink<RE::TESEquipEvent>
        {
        public:
            static EquipEventSink* GetSingleton()
            {
                static EquipEventSink singleton;
                return &singleton;
            }

            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESEquipEvent* a_event,
                RE::BSTEventSource<RE::TESEquipEvent>*) override
            {
                if (!a_event || !g_underwearArmo || !a_event->actor || !a_event->actor->IsPlayerRef()) {
                    return RE::BSEventNotifyControl::kContinue;
                }

                auto* form = RE::TESForm::LookupByID(a_event->baseObject);
                auto* armo = form ? form->As<RE::TESObjectARMO>() : nullptr;
                if (!armo || !armo->HasPartOf(kBodySlot)) {
                    return RE::BSEventNotifyControl::kContinue;
                }

                if (a_event->equipped) {
                    if (armo != g_underwearArmo) {
                        SKSE::log::debug("Player equipped body armor {} ({:#x}); queuing underwear removal.",
                            armo->GetName(), armo->GetFormID());
                        QueueCleanupCheck();
                    }
                } else {
                    if (armo == g_underwearArmo) {
                        // Player or another system explicitly unequipped underwear; allow staying naked.
                        SKSE::log::debug("Player unequipped underwear; not auto-re-equipping.");
                    } else {
                        SKSE::log::debug("Player unequipped body armor {} ({:#x}); queuing underwear check.",
                            armo->GetName(), armo->GetFormID());
                        QueueEquipCheck();
                    }
                }

                return RE::BSEventNotifyControl::kContinue;
            }
        };

        struct PlayerRemoveItemHook
        {
            static RE::ObjectRefHandle* Thunk(
                RE::PlayerCharacter*     a_this,
                RE::ObjectRefHandle*     a_hiddenReturn,
                RE::TESBoundObject*      a_item,
                std::int32_t             a_count,
                RE::ITEM_REMOVE_REASON   a_reason,
                RE::ExtraDataList*       a_extraList,
                RE::TESObjectREFR*       a_moveToRef,
                const RE::NiPoint3*      a_dropLoc,
                const RE::NiPoint3*      a_rotate) noexcept
            {
                if (a_this && g_underwearArmo && a_item == g_underwearArmo && !g_allowInternalRemove.load()) {
                    const bool blockTransfer =
                        a_reason == RE::ITEM_REMOVE_REASON::kDropping ||
                        a_reason == RE::ITEM_REMOVE_REASON::kStoreInContainer ||
                        a_reason == RE::ITEM_REMOVE_REASON::kStoreInTeammate ||
                        a_reason == RE::ITEM_REMOVE_REASON::kSelling;

                    if (blockTransfer) {
                        if (a_hiddenReturn) {
                            *a_hiddenReturn = RE::ObjectRefHandle{};
                        }
                        if (a_reason == RE::ITEM_REMOVE_REASON::kDropping) {
                            const auto& msg = Settings::Get().dropBlockedMessage;
                            if (!msg.empty()) {
                                RE::SendHUDMessage::ShowHUDMessage(msg.c_str());
                            }
                        }
                        if (auto* tasks = SKSE::GetTaskInterface()) {
                            tasks->AddTask([]() {
                                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                                    RE::SendUIMessage::SendInventoryUpdateMessage(player, nullptr);
                                }
                            });
                        }
                        SKSE::log::debug("Blocked player underwear RemoveItem (reason={}).",
                            static_cast<int>(a_reason));
                        return a_hiddenReturn;
                    }
                }

                bool removedWornBodyArmor = false;
                if (a_this && g_underwearArmo && a_item && a_item != g_underwearArmo) {
                    if (const auto* armo = a_item->As<RE::TESObjectARMO>(); armo && armo->HasPartOf(kBodySlot)) {
                        if (const auto* worn = a_this->GetWornArmor(kBodySlot); worn && worn == armo) {
                            removedWornBodyArmor = true;
                        }
                    }
                }

                auto* ret = func(a_this, a_hiddenReturn, a_item, a_count, a_reason, a_extraList, a_moveToRef, a_dropLoc, a_rotate);

                if (removedWornBodyArmor) {
                    QueueEquipCheck();
                }

                return ret;
            }

            static inline REL::Relocation<decltype(&Thunk)> func;
        };

        void InstallHooks()
        {
            if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
                holder->AddEventSink(EquipEventSink::GetSingleton());
                SKSE::log::info("Registered TESEquipEvent sink.");
            }

            REL::Relocation<std::uintptr_t> vtbl{ RE::PlayerCharacter::VTABLE[0] };
            PlayerRemoveItemHook::func = vtbl.write_vfunc(0x56, PlayerRemoveItemHook::Thunk);
            SKSE::log::info("Installed PlayerCharacter::RemoveItem vtable hook.");
        }
    }

    void Init()
    {
        auto* handler = RE::TESDataHandler::GetSingleton();
        if (!handler || !handler->LookupModByName(kPluginName)) {
            SKSE::log::error("{} is not active in load order; plugin disabled.", kPluginName);
            return;
        }

        g_underwearArmo = handler->LookupForm<RE::TESObjectARMO>(kArmoUnderwearID, kPluginName);
        g_underwearArma = handler->LookupForm<RE::TESObjectARMA>(kArmaUnderwearID, kPluginName);
        if (!g_underwearArmo || !g_underwearArma) {
            SKSE::log::error("Failed to resolve underwear records in {}; plugin disabled.", kPluginName);
            g_underwearArmo = nullptr;
            g_underwearArma = nullptr;
            return;
        }

        PopulateNpcRaces();
        ConfigureVisualAssets();
        ApplyTngCoveringKeyword();
        ResolveBathingForms();
        InstallHooks();

        // Apply Slot 52 after all plugins finish kDataLoaded (so TNG's CheckArmorPieces sees it as Slot-32 covering).
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([]() {
                EnsureSlot52OnUnderwear();
                g_slot52Applied.store(true);
                SKSE::log::info("Applied runtime Slot 52 mask to PUW_PlayerUnderwear.");
            });
        }

        SKSE::log::info("PlayerUnderwear initialized ({:#x}).", g_underwearArmo->GetFormID());
    }

    void OnGameLoaded()
    {
        if (!g_underwearArmo) {
            return;
        }

        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([]() {
                EnsureSlot52OnUnderwear();
                auto* player = RE::PlayerCharacter::GetSingleton();
                if (!player || !g_underwearArmo) {
                    return;
                }
                const auto* worn = player->GetWornArmor(kBodySlot);
                if (worn && worn != g_underwearArmo) {
                    RemoveAllPlayerUnderwear(player);
                } else {
                    const auto count = CountPlayerUnderwear(player);
                    if (count > 1) {
                        ScopedAllowRemove allow;
                        player->RemoveItem(g_underwearArmo, count - 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                        RE::SendUIMessage::SendInventoryUpdateMessage(player, nullptr);
                    }
                }
            });
        }
    }
}
