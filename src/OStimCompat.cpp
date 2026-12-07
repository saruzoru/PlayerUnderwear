// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Saruzoru

#include "OStimCompat.h"

#include <Windows.h>

namespace PUW::OStimCompat
{
    namespace
    {
        // Minimal ABI-compatible mirror of OStimNG's PluginInterface headers.
        class PluginInterface
        {
        public:
            PluginInterface() = default;
            virtual ~PluginInterface() = default;
            virtual std::uint32_t getVersion() = 0;
        };

        class InterfaceMap
        {
        public:
            virtual PluginInterface* queryInterface(const char* a_name) = 0;
            virtual bool             addInterface(const char* a_name, PluginInterface* a_pluginInterface) = 0;
            virtual PluginInterface* removeInterface(const char* a_name) = 0;
        };

        struct InterfaceExchangeMessage
        {
            enum : std::uint32_t
            {
                MESSAGE_TYPE = 'OST'
            };

            InterfaceMap* interfaceMap{ nullptr };
        };

        struct Thread;
        struct ThreadActor;
        struct ThreadBuilder;
        class ThreadEventListener;
        class ThreadActorEventListener;

        class ThreadInterface : public PluginInterface
        {
        public:
            static constexpr const char* NAME = "Threads";

            virtual Thread*        getThread(std::int32_t a_threadID) = 0;
            virtual void           registerThreadStartListener(ThreadEventListener* a_listener) = 0;
            virtual void           registerSpeedChangedListener(ThreadEventListener* a_listener) = 0;
            virtual void           registerNodeChangedListener(ThreadEventListener* a_listener) = 0;
            virtual void           registerClimaxListener(ThreadActorEventListener* a_listener) = 0;
            virtual void           registerThreadStopListener(ThreadEventListener* a_listener) = 0;
            virtual ThreadBuilder* createThreadBuilder(std::uint32_t a_actorCount, void** a_actors) = 0;
            virtual ThreadActor*   getActor(void* a_gameActor) = 0;
        };

        ThreadInterface* g_threadInterface{ nullptr };
        std::uint32_t    g_threadVersion{ 0 };
        bool             g_initialized{ false };

        InterfaceMap* QueryInterfaceMap()
        {
            if (const HMODULE ostim = GetModuleHandleA("OStim.dll")) {
                using RequestMapFn = InterfaceMap* (*)();
                const auto fn = reinterpret_cast<RequestMapFn>(
                    reinterpret_cast<void*>(GetProcAddress(ostim, "requestInterfaceMap")));
                if (fn) {
                    if (auto* map = fn()) {
                        return map;
                    }
                }
            }

            if (const auto* msgIntfc = SKSE::GetMessagingInterface()) {
                InterfaceExchangeMessage msg{};
                msgIntfc->Dispatch(InterfaceExchangeMessage::MESSAGE_TYPE, &msg, sizeof(msg), "OStim");
                if (msg.interfaceMap) {
                    return msg.interfaceMap;
                }
            }

            return nullptr;
        }
    }

    void Init()
    {
        if (g_initialized) {
            return;
        }

        if (!GetModuleHandleA("OStim.dll")) {
            SKSE::log::info("OStim.dll not loaded; OStim compatibility idle.");
            g_initialized = true;
            return;
        }

        auto* map = QueryInterfaceMap();
        if (!map) {
            SKSE::log::warn("OStim.dll is present but failed to return InterfaceMap.");
            return;
        }

        auto* raw = map->queryInterface(ThreadInterface::NAME);
        if (!raw) {
            SKSE::log::warn("OStim InterfaceMap missing 'Threads' interface.");
            g_initialized = true;
            return;
        }

        g_threadInterface = static_cast<ThreadInterface*>(raw);
        g_threadVersion = g_threadInterface->getVersion();
        g_initialized = true;
        SKSE::log::info("Connected to OStim ThreadInterface (packed version {:#010x}).", g_threadVersion);
    }

    bool IsPlayerInOStim(RE::PlayerCharacter* a_player)
    {
        if (!g_threadInterface) {
            return false;
        }
        // Thread ID 0 is reserved for the player thread in OStim and is registered before undressing.
        if (g_threadInterface->getThread(0) != nullptr) {
            return true;
        }
        // Extra safety if player participates in another thread (ABI v3 added in OStim 7.5+).
        if (g_threadVersion >= 0x07050000 && a_player && g_threadInterface->getActor(a_player) != nullptr) {
            return true;
        }
        return false;
    }
}
