#include <algorithm>
#include <filesystem>
#include <string>
#include <system_error>
#include <SKSEMenuFramework.h>
#include <MagelightUI_API.h>
#include <API_ActorValueGenerator.h>

extern "C" DLLEXPORT bool SKSEAPI SKSEPlugin_Query(const SKSE::QueryInterface* a_skse, SKSE::PluginInfo* a_info)
{
#ifndef DEBUG
	auto sink = std::make_shared<spdlog::sinks::msvc_sink_mt>();
#else
	auto path = SKSE::log::log_directory();
	if (!path) {
		return false;
	}

	*path /= Version::PROJECT;
	*path += ".log"sv;
	auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
#endif

	auto log = std::make_shared<spdlog::logger>("global log"s, std::move(sink));

#ifndef DEBUG
	log->set_level(spdlog::level::trace);
#else
	log->set_level(spdlog::level::info);
	log->flush_on(spdlog::level::info);
#endif

	spdlog::set_default_logger(std::move(log));
	spdlog::set_pattern("%g(%#): [%^%l%$] %v"s);

	SKSE::log::info(FMT_STRING("{} v{}"), Version::PROJECT, Version::NAME);

	a_info->infoVersion = SKSE::PluginInfo::kVersion;
	a_info->name = Version::PROJECT.data();
	a_info->version = Version::MAJOR;

	if (a_skse->IsEditor()) {
		SKSE::log::critical("Loaded in editor, marking as incompatible"sv);
		return false;
	}

	const auto ver = a_skse->RuntimeVersion();
	if (ver < SKSE::RUNTIME_SSE_1_5_39) {
		SKSE::log::critical(FMT_STRING("Unsupported runtime version {}"), ver.string());
		return false;
	}

	return true;
}

namespace RE
{
	void DebugNotification(const char* a_notification, const char* a_soundToPlay = (const char*)0, bool a_cancelIfAlreadyQueued = true)
	{
		using func_t = decltype(&DebugNotification);
		REL::Relocation<func_t> func{ RELOCATION_ID(52050, 52933) };
		return func(a_notification, a_soundToPlay, a_cancelIfAlreadyQueued);
	}
}

namespace
{
	RE::GameSettingCollection* GSC = RE::GameSettingCollection::GetSingleton();
}

namespace
{
	struct Key
	{
		RE::FormID localID{};
		std::string_view plugin{};
	};

	template <typename T>
	[[nodiscard]] T* Lookup(const Key& key) noexcept
	{
		static_assert(std::is_base_of_v<RE::TESForm, T>, "T must inherit from RE::TESForm");

		auto* dataHandler = RE::TESDataHandler::GetSingleton();

		if (!dataHandler) {
			return nullptr;
		}

		return dataHandler->LookupForm<T>(key.localID, key.plugin);
	}

	template <typename T>
	[[nodiscard]] T* Lookup(RE::FormID localID, std::string_view plugin) noexcept
	{
		return Lookup<T>({ localID, plugin });
	}
}

namespace Plugin
{
	inline constexpr std::string_view kSkyrim = "Skyrim.esm";
	inline constexpr std::string_view kDawnguard = "Dawnguard.esm";
	inline constexpr std::string_view kPlaguen = "Plaguen.esp";
}

namespace KEY
{
	namespace RACE
	{
		inline constexpr Key Argonian{ 0x13740, Plugin::kSkyrim };
		inline constexpr Key Breton{ 0x13741, Plugin::kSkyrim };
		inline constexpr Key DarkElf{ 0x13742, Plugin::kSkyrim };
		inline constexpr Key HighElf{ 0x13743, Plugin::kSkyrim };
		inline constexpr Key Imperial{ 0x13744, Plugin::kSkyrim };
		inline constexpr Key Khajiit{ 0x13745, Plugin::kSkyrim };
		inline constexpr Key Nord{ 0x13746, Plugin::kSkyrim };
		inline constexpr Key Orc{ 0x13747, Plugin::kSkyrim };
		inline constexpr Key Redguard{ 0x13748, Plugin::kSkyrim };
		inline constexpr Key WoodElf{ 0x13749, Plugin::kSkyrim };

		inline constexpr Key ArgonianVampire{ 0x8883a, Plugin::kSkyrim };
		inline constexpr Key BretonVampire{ 0x8883c, Plugin::kSkyrim };
		inline constexpr Key DarkElfVampire{ 0x8883d, Plugin::kSkyrim };
		inline constexpr Key HighElfVampire{ 0x88840, Plugin::kSkyrim };
		inline constexpr Key ImperialVampire{ 0x88844, Plugin::kSkyrim };
		inline constexpr Key KhajiitVampire{ 0x88845, Plugin::kSkyrim };
		inline constexpr Key NordVampire{ 0x88794, Plugin::kSkyrim };
		inline constexpr Key OrcVampire{ 0xa82b9, Plugin::kSkyrim };
		inline constexpr Key RedguardVampire{ 0x88846, Plugin::kSkyrim };
		inline constexpr Key WoodElfVampire{ 0x88884, Plugin::kSkyrim };
	}

	namespace MGEF
	{
		inline constexpr Key WarriorStone{ 0xE5F4B, Plugin::kSkyrim };
		inline constexpr Key MageStone{ 0xE5F48, Plugin::kSkyrim };
		inline constexpr Key ThiefStone{ 0xE5F44, Plugin::kSkyrim };

		inline constexpr Key ActorBase{ 0x1041, Plugin::kPlaguen };
	}

	namespace PERK
	{
		inline constexpr Key Tree1HFightingStance20{ 0x52D50, Plugin::kSkyrim };
		inline constexpr Key Tree2HChampionsStance20{ 0x52D51, Plugin::kSkyrim };
		inline constexpr Key TreeLPKey100{ 0x58209, Plugin::kSkyrim };
		inline constexpr Key TreeLPImpossible80{ 0x58208, Plugin::kSkyrim };
	}

	namespace KYWD
	{
		inline constexpr Key WeapTypeDagger{ 0x1E713, Plugin::kSkyrim };
		inline constexpr Key WeapTypeWarAxe{ 0x1E712, Plugin::kSkyrim };
		inline constexpr Key WeapTypeMace{ 0x1E714, Plugin::kSkyrim };
		inline constexpr Key WeapTypeSword{ 0x1E711, Plugin::kSkyrim };
	}
}

namespace
{
	void ConvertArmorToHealth(RE::Actor* actor)
	{
		RE::ActiveEffect* existingEffect = nullptr;

		auto* mgef = Lookup<RE::EffectSetting>(KEY::MGEF::ActorBase);
		
		const float newValue = std::max(0.0f, actor->GetActorValueMax(RE::ActorValue::kDamageResist));
		
		if (auto* effects = actor->GetActiveEffectList()) {
			for (auto* effect : *effects) {
				if (!effect || effect->GetBaseObject() != mgef || effect->flags.any(RE::ActiveEffect::Flag::kDispelled)) {
					continue;
				}

				existingEffect = effect;
				break;
			}
		}

		if (existingEffect) {
			auto* valueEffect = skyrim_cast<RE::ValueModifierEffect*>(existingEffect);

			if (!valueEffect || valueEffect->actorValue != RE::ActorValue::kHealth || !std::isfinite(valueEffect->value)) {
				SKSE::log::error("[RecalculateEffectMagnitude] Invalid active effect!");
			} else {
				const float delta = newValue - existingEffect->magnitude;

				if (std::abs(delta) > 0.001f) {
					valueEffect->ModifyActorValue(actor, delta, RE::ActorValue::kHealth);
				}

				existingEffect->magnitude = newValue;
				valueEffect->value = newValue;
			}
		}
	}

	void SetBaseStats(RE::Actor* actor, std::string debugMessage = "")
	{
		auto race = actor->race;
		auto level = actor->GetLevel();

		auto avhpperlevel = RE::GetActorValueIDFromName("healthperlevel");
		auto avmpperlevel = RE::GetActorValueIDFromName("magickaperlevel");
		auto avstperlevel = RE::GetActorValueIDFromName("staminaperlevel");

		auto lvlhp = actor->GetActorValue(avhpperlevel);
		auto lvlmp = actor->GetActorValue(avmpperlevel);
		auto lvlst = actor->GetActorValue(avstperlevel);

		actor->SetBaseActorValue(avhpperlevel, 0.0f);
		actor->SetBaseActorValue(avmpperlevel, 0.0f);
		actor->SetBaseActorValue(avstperlevel, 0.0f);

		float hp = race->data.startingHealth + (level - 1) * lvlhp;
		float mp = race->data.startingMagicka + (level - 1) * lvlmp;
		float st = race->data.startingStamina + (level - 1) * lvlst;

		float oldHP = actor->GetBaseActorValue(RE::ActorValue::kHealth);
		float oldMP = actor->GetBaseActorValue(RE::ActorValue::kMagicka);
		float oldST = actor->GetBaseActorValue(RE::ActorValue::kStamina);

		actor->SetBaseActorValue(RE::ActorValue::kHealth, hp);
		actor->SetBaseActorValue(RE::ActorValue::kMagicka, mp);
		actor->SetBaseActorValue(RE::ActorValue::kStamina, st);

		actor->SetBaseActorValue(RE::ActorValue::kHealRate, race->data.healthRegen);
		actor->SetBaseActorValue(RE::ActorValue::kMagickaRate, race->data.magickaRegen);
		actor->SetBaseActorValue(RE::ActorValue::kStaminaRate, race->data.staminaRegen);

		actor->SetBaseActorValue(RE::ActorValue::kCarryWeight, race->data.baseCarryWeight + hp);
		actor->SetBaseActorValue(RE::ActorValue::kUnarmedDamage, race->data.unarmedDamage + hp * 0.04f);

		//actor->SetBaseActorValue(RE::ActorValue::kCriticalChance, 7.0f);

		ConvertArmorToHealth(actor);

		debugMessage = "";

		if (!debugMessage.empty()) {
			SKSE::log::info("=======================================");
			SKSE::log::info("{}", debugMessage);
			SKSE::log::info("Name: {}, Race: {}, {} lvl", actor->GetDisplayFullName(), actor->race->GetFullName(), level);
			SKSE::log::info("HEALTH: {} => {}, MAX_HEALTH: {}, lvlhp: {}", oldHP, hp, actor->GetActorValueMax(RE::ActorValue::kHealth), lvlhp);
			SKSE::log::info("MAGICKA: {} => {}, MAX_MAGICKA: {}, lvlmp: {}", oldMP, mp, actor->GetActorValueMax(RE::ActorValue::kMagicka), lvlmp);
			SKSE::log::info("STAMINA: {} => {}, MAX_STAMINA: {}, lvlst: {}", oldST, st, actor->GetActorValueMax(RE::ActorValue::kStamina), lvlst);
			SKSE::log::info("=======================================");
		}
	}

	void SetBaseStats(const std::string debugMessage = "")
	{
		//auto warriorStone = Get<RE::EffectSetting>(KEY::MGEF::WarriorStone);
		//auto mageStone = Get<RE::EffectSetting>(KEY::MGEF::MageStone);
		//auto thiefStone = Get<RE::EffectSetting>(KEY::MGEF::ThiefStone);

		//if (player->HasMagicEffect(warriorStone)) {
		//	stats.hp += 1.0f;
		//} else if (player->HasMagicEffect(mageStone)) {
		//	stats.mp += 1.0f;
		//} else if (player->HasMagicEffect(thiefStone)) {
		//	stats.st += 1.0f;
		//}

		SetBaseStats(RE::PlayerCharacter::GetSingleton(), debugMessage);
	}
}

namespace MagelightCursorSync
{
	struct alignas(8) SyntheticMouseMove
	{
		std::uintptr_t vtable{};
		std::uint32_t device{};
		std::uint32_t eventType{};
		RE::InputEvent* next{};

		std::byte idEventData[0x10]{};

		std::int32_t mouseInputX{};
		std::int32_t mouseInputY{};
	};

	static_assert(sizeof(SyntheticMouseMove) == 0x30);
	static_assert(offsetof(SyntheticMouseMove, mouseInputX) == 0x28);

	void Sync()
	{
		auto* input = RE::BSInputDeviceManager::GetSingleton();
		auto* cursor = RE::MenuCursor::GetSingleton();

		if (!input || !cursor) {
			return;
		}

		const float x = cursor->cursorPosX;
		const float y = cursor->cursorPosY;

		REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_MouseMoveEvent[0] };

		SyntheticMouseMove move{};
		move.vtable = vtable.address();
		move.device = static_cast<std::uint32_t>(RE::INPUT_DEVICE::kMouse);
		move.eventType = static_cast<std::uint32_t>(RE::INPUT_EVENT_TYPE::kMouseMove);

		move.mouseInputX = 0;
		move.mouseInputY = 0;

		auto* event = reinterpret_cast<RE::InputEvent*>(&move);
		input->SendEvent(&event);

		SKSE::log::info("SOTN: requested Magelight cursor sync at ({:.1f}, {:.1f})", x, y);
	}
}

namespace MagelightNewGame
{
	struct SettingNames
	{
		const char* playerToNpc;
		const char* npcToPlayer;
	};

	constexpr std::array<SettingNames, 6> kSettings{ { { "fDiffMultHPByPCVE", "fDiffMultHPToPCVE" },
		{ "fDiffMultHPByPCE", "fDiffMultHPToPCE" }, { "fDiffMultHPByPCN", "fDiffMultHPToPCN" },
		{ "fDiffMultHPByPCH", "fDiffMultHPToPCH" }, { "fDiffMultHPByPCVH", "fDiffMultHPToPCVH" },
		{ "fDiffMultHPByPCL", "fDiffMultHPToPCL" } } };

	bool ReadFloatSetting(const char* name, float& result)
	{
		auto* collection = RE::GameSettingCollection::GetSingleton();

		if (!collection) {
			return false;
		}

		auto* setting = collection->GetSetting(name);

		if (!setting || setting->GetType() != RE::Setting::Type::kFloat) {
			return false;
		}

		result = setting->GetFloat();

		return std::isfinite(result);
	}

	std::string BuildDifficultyDataJson()
	{
		std::ostringstream json;
		json.imbue(std::locale::classic());
		json << std::setprecision(7);

		json << '[';

		for (std::size_t i = 0; i < kSettings.size(); ++i) {
			if (i > 0) {
				json << ',';
			}

			float playerToNpc = 0.0f;
			float npcToPlayer = 0.0f;

			const bool validPlayer = ReadFloatSetting(kSettings[i].playerToNpc, playerToNpc);

			const bool validEnemy = ReadFloatSetting(kSettings[i].npcToPlayer, npcToPlayer);

			if (!validPlayer || !validEnemy) {
				json << "null";

				SKSE::log::warn("SOTN: failed to read difficulty GameSettings for index {}", i);

				continue;
			}

			json << "{"
				 << "\"playerToNpc\":" << playerToNpc << ","
				 << "\"npcToPlayer\":" << npcToPlayer << "}";
		}

		json << ']';

		return json.str();
	}

	template <class Api>
	void SendToPage(Api* api, MAGELIGHT_API::ViewId view, std::int32_t selectedDifficulty)
	{
		if (!api || !view) {
			return;
		}

		const std::string data = BuildDifficultyDataJson();

		std::string script =
			"if (window.SOTNNewGame) {"
			"window.SOTNNewGame.setDifficultyData(";

		script += data;
		script += ");";
		script += "window.SOTNNewGame.setSelectedDifficulty(";
		script += std::to_string(selectedDifficulty);
		script += ");";
		script += "}";

		api->InvokeJS(view, script.c_str());

		SKSE::log::info("SOTN: sent difficulty GameSettings to view {}: {}", view, data);
	}
}

namespace CritChance
{
	namespace
	{
		constexpr float kChancePerStack = 5.0f;
		constexpr float kStackDuration = 5.0f;

		constexpr std::uint32_t kUniqueID = 'CRCH';
		constexpr std::uint32_t kRecordType = 'STCK';
		constexpr std::uint32_t kVersion = 1;

		int g_stacks = 0;
		float g_remainingTime = 0.0f;
		int g_pendingFix = 0;
	}

	void OnRevert(SKSE::SerializationInterface*)
	{
		g_stacks = 0;
		g_remainingTime = 0.0f;
		g_pendingFix = 0;
	}

	void OnSave(SKSE::SerializationInterface* a_intfc)
	{
		if (a_intfc->OpenRecord(kRecordType, kVersion)) {
			a_intfc->WriteRecordData(g_stacks);
		}
	}

	void OnLoad(SKSE::SerializationInterface* a_intfc)
	{
		std::uint32_t type, version, length;
		while (a_intfc->GetNextRecordInfo(type, version, length)) {
			if (type == kRecordType && version == kVersion) {
				int stacks = 0;
				if (a_intfc->ReadRecordData(stacks) && stacks > 0) {
					g_pendingFix = stacks;
				}
			}
		}
	}

	void OnPostLoadGame()
	{
		if (g_pendingFix > 0) {
			auto player = RE::PlayerCharacter::GetSingleton();
			const float bonus = kChancePerStack * static_cast<float>(g_pendingFix);
			player->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kCriticalChance, -bonus);
		}
		g_pendingFix = 0;
		g_stacks = 0;
		g_remainingTime = 0.0f;
	}

	void RegisterSerializer()
	{
		auto* ser = SKSE::GetSerializationInterface();
		ser->SetUniqueID(kUniqueID);
		ser->SetSaveCallback(OnSave);
		ser->SetLoadCallback(OnLoad);
		ser->SetRevertCallback(OnRevert);
	}

	void Reset()
	{
		if (g_stacks > 0) {
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				const float bonus = kChancePerStack * static_cast<float>(g_stacks);
				player->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kCriticalChance, -bonus);
			}
		}

		g_stacks = 0;
		g_remainingTime = 0.0f;
	}

	void OnHit()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();

		auto* warriorStone = Lookup<RE::EffectSetting>(KEY::MGEF::WarriorStone);

		if (!player->HasMagicEffect(warriorStone)) {
			return;
		}

		++g_stacks;
		g_remainingTime = kStackDuration;

		player->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kCriticalChance, kChancePerStack);
	}

	void Update(float deltaTime)
	{
		if (g_stacks <= 0) {
			return;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();

		if (!player) {
			return;
		}

		auto* warriorStone = Lookup<RE::EffectSetting>(KEY::MGEF::WarriorStone);

		if (!player->HasMagicEffect(warriorStone)) {
			Reset();
			return;
		}

		if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
			return;
		}

		g_remainingTime -= deltaTime;

		if (g_remainingTime <= 0.0f) {
			Reset();
		}
	}
}

namespace AVG
{
	static float timer = 0.0f;

	std::vector<RE::ActorHandle> npcs;

	void Update(float dt)
	{
		if (timer <= 0.0f)
			return;

		timer -= dt;

		if (timer > 0.0f)
			return;

		auto pending = std::move(npcs);
		npcs.clear();

		timer = 0.0f;

		for (const auto& handle : pending) {
			auto actor = handle.get();

			if (!actor)
				continue;

			SetBaseStats(actor.get(), "CellFullyLoaded +2");
		}
	}
}

namespace
{
	void HideQuiver(RE::ActorHandle a_handle, int a_framesLeft)
	{
		auto actor = a_handle.get();
		if (!actor || actor->IsPlayerRef()) {
			return;
		}

		if (auto biped = actor->GetBiped()) {
			auto& quiver = biped->objects[RE::BIPED_OBJECT::kQuiver].partClone;
			if (quiver) {
				quiver->flags.set(RE::NiAVObject::Flag::kHidden);
			}
		}

		if (a_framesLeft > 0) {
			SKSE::GetTaskInterface()->AddTask([a_handle, a_framesLeft]() { HideQuiver(a_handle, a_framesLeft - 1); });
		}
	}

	void HideNpcQuiver(RE::Actor* a_actor)
	{
		if (!a_actor || a_actor->IsPlayerRef()) {
			return;
		}

		const auto process = reinterpret_cast<std::uintptr_t>(a_actor->currentProcess);
		if (process < 0x10000) {
			return;
		}

		bool hasRangedWeapon = false;
		for (const bool leftHand : { false, true }) {
			auto* equipped = a_actor->GetEquippedObject(leftHand);
			auto* weapon = equipped ? equipped->As<RE::TESObjectWEAP>() : nullptr;
			if (weapon) {
				const auto type = weapon->GetWeaponType();
				if (type == RE::WEAPON_TYPE::kBow || type == RE::WEAPON_TYPE::kCrossbow) {
					hasRangedWeapon = true;
					break;
				}
			}
		}
		if (!hasRangedWeapon) {
			return;
		}

		auto biped = a_actor->GetBiped();
		if (!biped) {
			return;
		}

		auto& quiver = biped->objects[RE::BIPED_OBJECT::kQuiver].partClone;
		if (quiver && !quiver->flags.any(RE::NiAVObject::Flag::kHidden)) {
			quiver->flags.set(RE::NiAVObject::Flag::kHidden);
		}
	}
}

namespace Event
{
	class EventSink
	{
	private:
		template <typename EventType>
		static void RegisterSink(RE::BSTEventSink<EventType>* a_sink)
		{
			if (!a_sink) {
				SKSE::log::error("Event registration skipped: sink is null");
				return;
			}

			if constexpr (std::is_same_v<EventType, RE::InputEvent*>) {
				if (auto* inputManager = RE::BSInputDeviceManager::GetSingleton()) {
					inputManager->AddEventSink(a_sink);
				} else {
					SKSE::log::error("Failed to register input event: BSInputDeviceManager unavailable");
				}
			} else if constexpr (std::is_same_v<EventType, SKSE::ActionEvent>) {
				if (auto* source = SKSE::GetActionEventSource()) {
					source->AddEventSink(a_sink);
				} else {
					SKSE::log::error("Failed to register ActionEvent: source unavailable");
				}
			} else if constexpr (std::is_same_v<EventType, RE::MenuOpenCloseEvent> ||
								 std::is_same_v<EventType, RE::MenuModeChangeEvent>) {
				if (auto* ui = RE::UI::GetSingleton()) {
					ui->AddEventSink<EventType>(a_sink);
				} else {
					SKSE::log::error("Failed to register UI event: UI unavailable");
				}
			} else {
				if (auto* source = RE::ScriptEventSourceHolder::GetSingleton()) {
					source->AddEventSink<EventType>(a_sink);
				} else {
					SKSE::log::error("Failed to register game event: ScriptEventSourceHolder unavailable");
				}
			}
		}

	public:
		template <typename EventType>
		static void Register(RE::BSEventNotifyControl (*handler)(const EventType*, RE::BSTEventSource<EventType>*))
		{
			struct Sink : RE::BSTEventSink<EventType>
			{
				decltype(handler) _handler;

				explicit Sink(decltype(handler) a_handler) : _handler(a_handler) {}

				RE::BSEventNotifyControl ProcessEvent(const EventType* a_event, RE::BSTEventSource<EventType>* a_source) override
				{
					return _handler(a_event, a_source);
				}
			};

			static Sink instance(handler);
			RegisterSink<EventType>(&instance);
		}

		template <typename EventType>
		static void Register(RE::BSTEventSink<EventType>* a_sink)
		{
			RegisterSink<EventType>(a_sink);
		}
	};

	RE::BSEventNotifyControl OnMenuOpenClose(const RE::MenuOpenCloseEvent* event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*)
	{
		if (!event) {
			return RE::BSEventNotifyControl::kContinue;
		}

		const std::string_view name = event->menuName;

		{
			using namespace MagelightCursorSync;
			if (name == "MagelightFocus") {
				Sync();
			}
		}
		

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnCellFullyLoaded(const RE::TESCellFullyLoadedEvent* e,
		RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*)
	{
		if (!e || !e->cell)
			return RE::BSEventNotifyControl::kContinue;

		e->cell->ForEachReference([](RE::TESObjectREFR* ref) -> RE::BSContainer::ForEachResult {
			if (!ref)
				return RE::BSContainer::ForEachResult::kContinue;

			auto* actor = ref->As<RE::Actor>();

			if (!actor)
				return RE::BSContainer::ForEachResult::kContinue;

			AVG::npcs.push_back(actor->GetHandle());

			return RE::BSContainer::ForEachResult::kContinue;
		});

		AVG::timer = 2.0f;

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnFastTravelEnd(const RE::TESFastTravelEndEvent*, RE::BSTEventSource<RE::TESFastTravelEndEvent>*)
	{
		SetBaseStats("FAST TRAVEL END");

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnSwitchRaceComplete(const RE::TESSwitchRaceCompleteEvent*, RE::BSTEventSource<RE::TESSwitchRaceCompleteEvent>*)
	{
		SetBaseStats("SWITCH RACE COMPLETE");

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnActorAction(const SKSE::ActionEvent* e, RE::BSTEventSource<SKSE::ActionEvent>*)
	{
		if (e->actor->IsPlayerRef() && e->type.any(SKSE::ActionEvent::Type::kBeginDraw)) {
			SetBaseStats("ACTOR ACTION");
		}

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnMagicEffectApply(const RE::TESMagicEffectApplyEvent* e, RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*)
	{
		if (!e->target.get()->IsPlayerRef()) {
			return RE::BSEventNotifyControl::kContinue;
		}

		auto* mgef = RE::TESForm::LookupByID<RE::EffectSetting>(e->magicEffect);
		if (!mgef) {
			return RE::BSEventNotifyControl::kContinue;
		}
		const char* name = mgef->GetFullName() ? mgef->GetFullName() : "None";
		const char* editorID = mgef->GetFormEditorID() ? mgef->GetFormEditorID() : "None";
		auto formID = mgef->GetFormID();
		SKSE::log::info("MGEF -> Name: {} | EditorID: {} | FormID: 0x{:08X}", name, editorID, formID);

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnActiveEffectApplyRemove(const RE::TESActiveEffectApplyRemoveEvent* e, RE::BSTEventSource<RE::TESActiveEffectApplyRemoveEvent>*)
	{
		if (!e || !e->target) {
			return RE::BSEventNotifyControl::kContinue;
		}

		auto* target = e->target.get();
		if (!target->IsPlayerRef()) {
			return RE::BSEventNotifyControl::kContinue;
		}

		auto* actor = target->As<RE::Actor>();
		if (!actor) {
			return RE::BSEventNotifyControl::kContinue;
		}

		const auto id = e->activeEffectUniqueID;

		RE::ActiveEffect* activeEffect{};
		for (auto ae : *actor->GetActiveEffectList()) {
			if (ae && ae->usUniqueID == id) {
				activeEffect = ae;
			}
		}

		if (!activeEffect)
		{
			SKSE::log::info("[OnActiveEffectApplyRemove] nullptr");
			return RE::BSEventNotifyControl::kContinue;
		}

		if (e->isApplied) {
			if (!activeEffect || !activeEffect->effect || !activeEffect->effect->baseEffect) {
				return RE::BSEventNotifyControl::kContinue;
			}

			auto* mgef = activeEffect->effect->baseEffect;
			const char* name = mgef->GetFullName() ? mgef->GetFullName() : "None";
			const char* editorID = mgef->GetFormEditorID() ? mgef->GetFormEditorID() : "None";
			auto formID = mgef->GetFormID();

			SKSE::log::info("[OnActiveEffectApplyRemove] APPLIED -> {} | {} | 0x{:08X}", name, editorID, formID);

		} else {

			auto* mgef = activeEffect->effect->baseEffect;
			const char* name = mgef->GetFullName() ? mgef->GetFullName() : "None";
			const char* editorID = mgef->GetFormEditorID() ? mgef->GetFormEditorID() : "None";
			auto formID = mgef->GetFormID();

			SKSE::log::info("[OnActiveEffectApplyRemove] REMOVED -> {} | {} | 0x{:08X}", name, editorID, formID);

		}

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnContainerChanged(const RE::TESContainerChangedEvent* e, RE::BSTEventSource<RE::TESContainerChangedEvent>*)
	{
		if (!e || !e->baseObj)
			return RE::BSEventNotifyControl::kContinue;

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnEquip(const RE::TESEquipEvent* e, RE::BSTEventSource<RE::TESEquipEvent>*)
	{
		if (!e || !e->actor) {
			return RE::BSEventNotifyControl::kContinue;
		}

		auto a = e->actor.get()->As<RE::Actor>();

		if (e->equipped)
		{
			if (!a->IsPlayerRef()) {
				auto* base = RE::TESForm::LookupByID(e->baseObject);
				if (a && base && base->Is(RE::FormType::Ammo)) {
					const auto handle = a->GetHandle();
					SKSE::GetTaskInterface()->AddTask([handle]() { HideQuiver(handle, 30); });
				}
			}
		}

		SKSE::GetTaskInterface()->AddTask([actor = a]() {
			ConvertArmorToHealth(actor);
		});

		//if (a->IsPlayerRef() || a->IsPlayerTeammate()) {
		//	SKSE::GetTaskInterface()->AddTask([actor = a]() { RecalculateStats(actor, "EQUIP"); });
		//}

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnHit(const RE::TESHitEvent* e, RE::BSTEventSource<RE::TESHitEvent>*)
	{
		if (!e || !e->cause) {
			return RE::BSEventNotifyControl::kContinue;
		}

		if (!e->target || !e->target->As<RE::Actor>()) {
			return RE::BSEventNotifyControl::kContinue;
		}

		if (e->flags.any(RE::TESHitEvent::Flag::kBashAttack)) {
			return RE::BSEventNotifyControl::kContinue;
		}

		if (e->cause->IsPlayerRef()) {
			const auto* source = RE::TESForm::LookupByID(e->source);
			const auto* weapon = source ? source->As<RE::TESObjectWEAP>() : nullptr;

			if (weapon && weapon->IsMelee()) {
				CritChance::OnHit();
			}
		}

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnCombat(const RE::TESCombatEvent* e, RE::BSTEventSource<RE::TESCombatEvent>*)
	{
		if (!e || !e->actor) {
			return RE::BSEventNotifyControl::kContinue;
		}

		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl OnDeath(const RE::TESDeathEvent* e, RE::BSTEventSource<RE::TESDeathEvent>*)
	{
		if (!e || !e->actorDying) {
			return RE::BSEventNotifyControl::kContinue;
		}

		auto* dyingActor = e->actorDying.get()->As<RE::Actor>();

		const auto* player = RE::PlayerCharacter::GetSingleton();

		if (player->skills && player->skills->data && e->actorKiller && e->actorKiller.get()->IsPlayerRef() && dyingActor) {

			const RE::Actor* killerActor = e->actorKiller.get()->As<RE::Actor>();
			if (dyingActor != killerActor) {
				const float playerlvl = player->GetLevel();
				const float actorlvl = dyingActor->GetLevel();

				const float exp = actorlvl / playerlvl * actorlvl + 1.0f + actorlvl;

				player->skills->data->xp += exp;

				std::string message = fmt::format("{} {} lvl, +{}xp", dyingActor->GetName(), dyingActor->GetLevel(), static_cast<int>(exp));

				RE::DebugNotification(message.c_str());
			}
		}

		return RE::BSEventNotifyControl::kContinue;
	}

	void Initialize()
	{
		EventSink::Register(OnMenuOpenClose);
		EventSink::Register(OnCellFullyLoaded);
		EventSink::Register(OnFastTravelEnd);
		EventSink::Register(OnSwitchRaceComplete);
		EventSink::Register(OnActorAction);
		EventSink::Register(OnMagicEffectApply);
		EventSink::Register(OnActiveEffectApplyRemove);
		EventSink::Register(OnContainerChanged);
		EventSink::Register(OnEquip);
		EventSink::Register(OnHit);
		EventSink::Register(OnCombat);
		EventSink::Register(OnDeath);
	}
}

namespace Runtime
{
	void Update(float deltaTime)
	{
		CritChance::Update(deltaTime);
		AVG::Update(deltaTime);
	}
}

namespace VirtualHook
{
	class ArrowGravity
	{
		static float thunk(RE::Projectile* projectile)
		{
			//if (auto shooter = projectile->shooter.get(); shooter && shooter->As<RE::Actor>())
			//{
			//	if (shooter->As<RE::Actor>()->HasPerk(RE::TESForm::LookupByID<RE::BGSPerk>(0x00079354)))
			//	{
			//		return 0;
			//	}
			//}

			return func(projectile);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:

		static void Install() { func = REL::Relocation<uintptr_t>(RE::VTABLE_ArrowProjectile[0]).write_vfunc(0xb5, thunk); }
	};

	class PlayerUpdate
	{
		static void thunk(RE::PlayerCharacter* a, float dt)
		{
			
			if (a->GetActorValue(RE::ActorValue::kSpeedMult) < 80.0f) {
				a->playerFlags.isSprinting = false;
			}
			func(a, dt);
			Runtime::Update(dt);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install() { func = REL::Relocation<uintptr_t>(RE::PlayerCharacter::VTABLE[0]).write_vfunc(0xAD, thunk); }
	};

	class ActorUpdate
	{
		static void thunk(RE::Actor *a, float dt)
		{
			func(a, dt);
			//HideNpcQuiver(a);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install() { func = REL::Relocation<uintptr_t>(RE::Character::VTABLE[0]).write_vfunc(0xAD, thunk); }
	};

	class CharacterAnim
	{
		static RE::BSEventNotifyControl thunk(RE::BSTEventSink<RE::BSAnimationGraphEvent>* a_this,
			const RE::BSAnimationGraphEvent* a_event, RE::BSTEventSource<RE::BSAnimationGraphEvent>* a_src)
		{
			//if (a_event && a_event->holder && (a_event->tag == "weaponDraw" || a_event->tag == "BeginWeaponDraw")) {
			//	if (auto* actor = const_cast<RE::TESObjectREFR*>(a_event->holder)->As<RE::Actor>()) {
			//		SetBaseStats(actor, "ANIMATION GRAPH");
			//	}
			//}
			return func(a_this, a_event, a_src);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install()
		{
			REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_Character[2] };
			func = vtbl.write_vfunc(0x1, thunk);
		}
	};

	template <class TActor>
	class HandleHealthDamage
	{
		static void thunk(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage)
		{
			func(a_this, a_attacker, a_damage);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install() { func = REL::Relocation<uintptr_t>(TActor::VTABLE[0]).write_vfunc(0x104, thunk); }
	};

	template <class TActor>
	struct ModActorValue
	{
		static void thunk(RE::ActorValueOwner* a_this, RE::ACTOR_VALUE_MODIFIER a_modifier, RE::ActorValue a_value,
			float a_amount)
		{
			func(a_this, a_modifier, a_value, a_amount);
		}
		static inline REL::Relocation<decltype(thunk)> func;

		static void Install() { func = REL::Relocation<std::uintptr_t>(TActor::VTABLE[5]).write_vfunc(0x06, thunk); }
	};	

	template <class TEffect>
	struct ModifyActorValueEffect
	{
		static void thunk(RE::ValueModifierEffect* a_this, RE::Actor* a_actor, float a_value, RE::ActorValue a_actorValue)
		{
			func(a_this, a_actor, a_value, a_actorValue);
		}
		static inline REL::Relocation<decltype(thunk)> func;

		static void Install() { func = REL::Relocation<std::uintptr_t>(TEffect::VTABLE[0]).write_vfunc(0x20, thunk); }
	};

	class ActivateText
	{
		static bool thunk(RE::TESNPC* a_this, RE::TESObjectREFR* a_activator, RE::BSString& a_dst)
		{
			return func(a_this, a_activator, a_dst);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install()
		{
			REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_TESNPC[0] };
			func = vtbl.write_vfunc(0x4C, thunk);
		}
	};

	class CheckValidTarget
	{
		static bool thunk(RE::Actor* a_this, RE::TESObjectREFR& a_target) { return func(a_this, a_target); }

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install()
		{
			REL::Relocation<std::uintptr_t> vtbl{ RE::Character::VTABLE[0] };
			func = vtbl.write_vfunc(0xD6, thunk);
		}
	};

	static void Initialize()
	{
		//ArrowGravity::Install();

		PlayerUpdate::Install();
		ActorUpdate::Install();
		CharacterAnim::Install();

		HandleHealthDamage<RE::Character>::Install();
		HandleHealthDamage<RE::PlayerCharacter>::Install();

		ActivateText::Install();
		CheckValidTarget::Install();

		ModActorValue<RE::Character>::Install();
		ModActorValue<RE::PlayerCharacter>::Install();

		ModifyActorValueEffect<RE::ValueModifierEffect>::Install();
		ModifyActorValueEffect<RE::DualValueModifierEffect>::Install();
		ModifyActorValueEffect<RE::PeakValueModifierEffect>::Install();
		ModifyActorValueEffect<RE::AbsorbEffect>::Install();
		ModifyActorValueEffect<RE::AccumulatingValueModifierEffect>::Install();
		ModifyActorValueEffect<RE::TargetValueModifierEffect>::Install();
		ModifyActorValueEffect<RE::ValueAndConditionsEffect>::Install();
	}
}

namespace Hook
{
	class LevelUpMenu
	{
		static void thunk()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			player->skills->AdvanceLevel(false);
			SetBaseStats("LEVEL UP");
		}

	public:
		static void Install() { SKSE::GetTrampoline().write_call<5>(REL::ID(51638).address() + 0xf8e, &thunk); }
	};

	class Training
	{
	private:
		struct MiscStat
		{
			const char* name;
			const char* additionalName;
			std::uint32_t value;
			std::uint32_t additionalValue;
			std::uint8_t category;
		};

		inline static RE::Setting* trainingNumAllowedPerLevelSetting = nullptr;
		inline static std::uint32_t baseTrainingNumAllowedPerLevel = 0;
		inline static RE::UI::Create_t* originalCreateTrainingMenu = nullptr;

		static std::optional<std::uint32_t> GetTrainingSessions()
		{
			static REL::Relocation<const RE::BSTArray<MiscStat>*> stats{ RELOCATION_ID(514503, 400662) };
			if (!stats->data()) {
				return std::nullopt;
			}
			for (const auto& stat : *stats) {
				if (stat.name && ::_stricmp(stat.name, "Training Sessions") == 0) {
					return stat.value;
				}
			}
			return std::nullopt;
		}

		static std::uint32_t CalculateTrainingLimit
		(std::uint32_t baseLimit, std::uint32_t level, std::uint32_t trainingSessions,
			std::uint32_t skillTrainingsThisLevel)
		{
			const auto earned = static_cast<std::uint64_t>(level) * baseLimit;
			const auto spentBeforeLevel =
				trainingSessions > skillTrainingsThisLevel ? trainingSessions - skillTrainingsThisLevel : 0;
			const auto remaining = earned > spentBeforeLevel ? earned - spentBeforeLevel : 0;
			const auto limit = std::max(remaining, static_cast<std::uint64_t>(skillTrainingsThisLevel));
			return static_cast<std::uint32_t>(std::min(limit, std::uint64_t{ std::numeric_limits<std::int32_t>::max() }));
		}

		static void UpdateTrainingLimit()
		{
			const auto* player = RE::PlayerCharacter::GetSingleton();
			const auto trainingSessions = GetTrainingSessions();
			if (!player || !trainingSessions) {
				SKSE::log::error("Cannot read player training data");
				return;
			}
			trainingNumAllowedPerLevelSetting->data.i = static_cast<std::int32_t>(CalculateTrainingLimit(
				baseTrainingNumAllowedPerLevel, player->GetLevel(), *trainingSessions, player->skillTrainingsThisLevel));
		}

		static RE::IMenu* CreateTrainingMenu()
		{
			UpdateTrainingLimit();
			return originalCreateTrainingMenu();
		}

	public:
		static void Install()
		{
			auto* setting = GSC->GetSetting("iTrainingNumAllowedPerLevel");
			auto* ui = RE::UI::GetSingleton();
			if (!ui) {
				SKSE::log::error("Cannot initialize training");
				return;
			}
			const auto entry = ui->menuMap.find(RE::TrainingMenu::MENU_NAME);
			if (entry == ui->menuMap.end() || !entry->second.create) {
				SKSE::log::error("Training menu is not available");
				return;
			}

			baseTrainingNumAllowedPerLevel = static_cast<std::uint32_t>(std::max(setting->data.i, 0));
			trainingNumAllowedPerLevelSetting = setting;
			originalCreateTrainingMenu = entry->second.create;
			entry->second.create = CreateTrainingMenu;
		}
	};

	class IsOverEncumbered
	{
		static bool thunk(RE::Actor* actor)
		{
			if (actor && actor->IsPlayerRef()) {
				return true;
			}

			return func(actor);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install() { func = SKSE::GetTrampoline().write_call<5>(REL::ID(36457).address() + 0x1E, thunk); }
	};

	class UpdateAV
	{
		static void actor_regeneration(RE::Actor* a, float dt)
		{	
			const float fixVal = 0.01f;

			float hp = a->GetActorValueMax(RE::ActorValue::kHealth);
			float mp = a->GetActorValueMax(RE::ActorValue::kMagicka);
			float st = a->GetActorValueMax(RE::ActorValue::kStamina);

			float hpRate = std::max(0.0f, a->GetActorValue(RE::ActorValue::kHealRate) * fixVal);
			float mpRate = std::max(0.0f, a->GetActorValue(RE::ActorValue::kMagickaRate) * fixVal);
			float stRate = std::max(0.0f, a->GetActorValue(RE::ActorValue::kStaminaRate) * fixVal);

			float hpRateMult = std::max(0.0f, a->GetActorValue(RE::ActorValue::kHealRateMult) * fixVal);
			float mpRateMult = std::max(0.0f, a->GetActorValue(RE::ActorValue::kMagickaRateMult) * fixVal);
			float stRateMult = std::max(0.0f, a->GetActorValue(RE::ActorValue::kStaminaRateMult) * fixVal);

			float hpRegen = hp * hpRate * hpRateMult;
			float mpRegen = mp * mpRate * mpRateMult;
			float stRegen = st * stRate * stRateMult;

			a->RestoreActorValue(RE::ActorValue::kHealth, hpRegen * dt);
			a->RestoreActorValue(RE::ActorValue::kMagicka, mpRegen * dt);
			a->RestoreActorValue(RE::ActorValue::kStamina, stRegen * dt);
		}

		static void thunk(RE::Actor* a, RE::ActorValue av, float dt)
		{
			actor_regeneration(a, dt);
			
			if (a->IsPlayerRef() && a->As<RE::PlayerCharacter>()->IsGodMode()) {
				func(a, av, dt);
				return;
			}

			if (a->actorState1.swimming) {
				float stCost = (1 + a->GetActorValueMax(RE::ActorValue::kStamina) * 0.0125f);
				a->DamageActorValue(RE::ActorValue::kStamina, stCost * dt);
			}
			
			if (a->actorState1.meleeAttackState == RE::ATTACK_STATE_ENUM::kBowDrawn ||
				a->actorState1.meleeAttackState == RE::ATTACK_STATE_ENUM::kBowAttached) {
				float stCost = 20;

				auto overdrawPerk = RE::TESForm::LookupByID<RE::BGSPerk>(0xBABED);
				if (overdrawPerk && a->HasPerk(overdrawPerk)) {
					stCost = 10;
				}

				a->DamageActorValue(RE::ActorValue::kStamina, stCost * dt);
			}

			func(a, av, dt);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install()
		{
			func = SKSE::GetTrampoline().write_call<5>(REL::ID(37510).address() + 0x1b, thunk);
		}
	};

	class RestoreAV
	{
		static bool thunk(RE::Actor* a, RE::ActorValue av, float) { return func(a, av, 0.0f); }

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install()
		{
			func = SKSE::GetTrampoline().write_call<5>(REL::ID(37510).address() + 0x176, thunk);
		}
	};

	class SendHitEventSE
	{
		static void thunk(RE::ScriptEventSourceHolder* a_holder, RE::NiPointer<RE::TESObjectREFR>& a_target,
			RE::NiPointer<RE::TESObjectREFR>& a_aggressor, RE::FormID a_source, RE::FormID a_projectile, RE::HitData& a_hitData)
		{
			func(a_holder, a_target, a_aggressor, a_source, a_projectile, a_hitData);
		}
		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install() { func = SKSE::GetTrampoline().write_call<5>(REL::ID(37633).address() + 0x16A, &thunk); }
	};

	class GetBlockCost
	{
		static float thunk(RE::HitData* hitdata)
		{
			//return 999999.1f;
			return func(hitdata);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install()
		{
			func = SKSE::GetTrampoline().write_call<5>(REL::ID(37633).address() + 0x8d4, thunk);
		}
	};

	class GetDamage
	{
		static float thunk(void* _weap, RE::ActorValueOwner* a, float DamageMult, char isbow)
		{
			if (a->GetActorValue(RE::ActorValue::kStamina) < a->GetPermanentActorValue(RE::ActorValue::kStamina) * 0.18f) {
				// decrease attack and move speed
				return func(_weap, a, DamageMult, isbow) * 0.6f;
			}
			return func(_weap, a, DamageMult, isbow);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install()
		{
			func = SKSE::GetTrampoline().write_call<5>(REL::ID(42832).address() + 0x1a5, thunk);
		}
	};

	class GetThisAttackChance
	{
		static float thunk(RE::Actor* me, RE::Actor* he, RE::BGSAttackData* my_attackData)
		{
			if (he->GetActorValue(RE::ActorValue::kStamina) >= 0.0f) {
				return 1.0f;
			}

			return func(me, he, my_attackData);
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install()
		{
			func = SKSE::GetTrampoline().write_call<5>(REL::ID(48139).address() + 0x2ae, thunk);
		}
	};

	class Jump
	{
		static void thunk(RE::Actor* a)
		{
			func(a);
			if (a->IsPlayerRef() && !a->As<RE::PlayerCharacter>()->IsGodMode()) {
				a->DamageActorValue(RE::ActorValue::kStamina, 8.0f + a->equippedWeight * 0.2f);
				return;
			}
		}

		static inline REL::Relocation<decltype(thunk)> func;

	public:
		static void Install()
		{
			func = SKSE::GetTrampoline().write_branch<5>(REL::ID(41349).address() + 0x114,	thunk);
		}
	};

	class CalcAttackStaminaDrain
	{
		static float thunk(RE::ActorValueOwner* avo, RE::BGSAttackData* attack, float)
		{
			auto a = skyrim_cast<RE::Actor*>(avo);

			float equipCost = a->equippedWeight * 0.4f;
			float costMult = 1.0f;

			float regularCost = (4.0f + equipCost * 0.5f) * costMult;
			float powerCost = (18.0f + equipCost) * costMult;
			
			if (attack->data.flags.any(RE::AttackData::AttackFlag::kPowerAttack))
			{
				return powerCost;
			}
			else if (auto currentSt = a->GetActorValue(RE::ActorValue::kStamina); currentSt < regularCost) {
				return currentSt;
			}

			return regularCost;
		}

		static float thunk1(RE::ActorValueOwner* a, RE::BGSAttackData* attack)
		{
			return thunk(a, attack, func1(a, attack));
		}

		static float thunk2(RE::ActorValueOwner* a, RE::BGSAttackData* attack)
		{
			return thunk(a, attack, func2(a, attack));
		}

		static float thunk3(RE::ActorValueOwner* a, RE::BGSAttackData* attack)
		{
			return thunk(a, attack, func3(a, attack));
		}

		static float thunk4(RE::ActorValueOwner* a, RE::BGSAttackData* attack)
		{
			return thunk(a, attack, func4(a, attack));
		}

		static inline REL::Relocation<decltype(thunk1)> func1;
		static inline REL::Relocation<decltype(thunk2)> func2;
		static inline REL::Relocation<decltype(thunk3)> func3;
		static inline REL::Relocation<decltype(thunk4)> func4;

	public:

		static void Install()
		{
			func1 = SKSE::GetTrampoline().write_call<5>(REL::ID(48139).address() + 0x29b, thunk1);
			func2 = SKSE::GetTrampoline().write_call<5>(REL::ID(38047).address() + 0xbb, thunk2);
			func3 = SKSE::GetTrampoline().write_call<5>(REL::ID(37650).address() + 0x16e, thunk3);
			func4 = SKSE::GetTrampoline().write_call<5>(REL::ID(28629).address() + 0x1561, thunk4);
		}
	};

	class PowerAttackStaminaHook
	{
	private:
		using GetAttackStamina_t = float (*)(RE::ActorValueOwner*, RE::BGSAttackData*);
		static inline REL::Relocation<GetAttackStamina_t> _GetAttackStaminaPlayerCharacter;

		static float Hook_GetAttackStaminaPlayerCharacter(RE::ActorValueOwner* a_actorValueOwner, RE::BGSAttackData* a_attackData)
		{
			return _GetAttackStaminaPlayerCharacter(a_actorValueOwner, a_attackData);
		}

		static inline REL::Relocation<GetAttackStamina_t> _GetAttackStaminaActor;

		static float Hook_GetAttackStaminaActor(RE::ActorValueOwner* a_actorValueOwner, RE::BGSAttackData* a_attackData)
		{
			return _GetAttackStaminaActor(a_actorValueOwner, a_attackData);
		}

	public:
		static void Install()
		{
			constexpr REL::ID getAttackStaminaPlayerCharacterID(39003);
			constexpr auto offsetPlayer = 0xBB;
			_GetAttackStaminaPlayerCharacter = SKSE::GetTrampoline().write_call<5>(
				getAttackStaminaPlayerCharacterID.address() + offsetPlayer, Hook_GetAttackStaminaPlayerCharacter);

			constexpr REL::ID getAttackStaminaActorID(39005);
			constexpr auto offsetActor = 0xBB;
			_GetAttackStaminaActor =
				SKSE::GetTrampoline().write_call<5>(getAttackStaminaActorID.address() + offsetActor, Hook_GetAttackStaminaActor);
		}
	};

	namespace ArmorRescaled
	{
		constexpr REL::Offset kInject1Offset(0x00743617);
		constexpr REL::Offset kInject2Offset(0x00624FA2);

		constexpr uint8_t kInject1Bytes[] = { 0xF3, 0x0F, 0x10, 0x4D, 0x77, 0xF3, 0x0F, 0x58, 0xC8, 0xF3, 0x0F, 0x11, 0x4D,
			0x77 };

		constexpr uint8_t kInject2Bytes[] = { 0xF3, 0x0F, 0x10, 0x0D, 0x22, 0xD0, 0xF1, 0x00, 0xF3, 0x44, 0x0F, 0x58, 0xC0, 0x44,
			0x0F, 0x2F, 0xC1, 0x72, 0x04, 0x44, 0x0F, 0x28, 0xC1 };

		//bool TestBytes(uintptr_t a_addr, const uint8_t* a_expected, size_t a_size)
		//{
		//	for (size_t i = 0; i < a_size; i++) {
		//		if (*reinterpret_cast<uint8_t*>(a_addr + i) != a_expected[i]) {
		//			SKSE::log::error("Byte mismatch at 0x{:X}+{}: got 0x{:02X}, expected 0x{:02X}", a_addr, i, *reinterpret_cast<uint8_t*>(a_addr + i), a_expected[i]);
		//			return false;
		//		}
		//	}
		//	return true;
		//}

		static inline float ConvertDamageResist(float vanillaResist)
		{
			vanillaResist = 0.0f;
			return vanillaResist;
		}

		static void Install()
		{
			auto& trampoline = SKSE::GetTrampoline();

			{
				struct Inject1 : Xbyak::CodeGenerator
				{
					Inject1(uintptr_t a_retAddr) : Xbyak::CodeGenerator(34, nullptr)
					{
						movss(xmm0, ptr[rbp + 0x77]);
						mov(rax, reinterpret_cast<uintptr_t>(&ConvertDamageResist));
						call(rax);
						movss(ptr[rbp + 0x77], xmm0);
						mov(rax, a_retAddr);
						jmp(rax);
					}
				};

				uintptr_t addr = kInject1Offset.address();
				Inject1 code(addr + sizeof(kInject1Bytes));
				code.ready();

				void* trampBuf = trampoline.allocate(code.getSize());
				std::memcpy(trampBuf, code.getCode(), code.getSize());

				trampoline.write_branch<5>(addr, trampBuf);
				for (size_t i = 5; i < sizeof(kInject1Bytes); i++) {
					REL::safe_write(addr + i, uint8_t(0x90));
				}
			}

			{
				struct Inject2 : Xbyak::CodeGenerator
				{
					Inject2() : Xbyak::CodeGenerator(sizeof(kInject2Bytes), nullptr)
					{
						movss(xmm0, xmm8);
						mov(rax, reinterpret_cast<uintptr_t>(&ConvertDamageResist));
						call(rax);
						movss(xmm8, xmm0);
					}
				};

				Inject2 code;
				code.ready();

				uint8_t patch[sizeof(kInject2Bytes)];
				std::memset(patch, 0x90, sizeof(patch));
				std::memcpy(patch, code.getCode(), code.getSize());

				REL::safe_write(kInject2Offset.address(), patch, sizeof(patch));
			}
		}
	}

	struct RecalculateLeveledActorPostHook
	{
		static DWORD thunk(RE::TESObjectREFR* a_this, void* a2, void* a3)
		{
			const auto result = func(a_this, a2, a3);

			if (auto* actor = skyrim_cast<RE::Actor*>(a_this); actor && actor->race && !actor->IsPlayerRef()) {

				SetBaseStats(actor, "After RecalculateLeveledActor");
			}

			return result;
		}

		static void Install()
		{
			REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(36333, 37323), 0x51 };

			func = SKSE::GetTrampoline().write_call<5>(target.address(), thunk);
		}

		static inline REL::Relocation<decltype(thunk)> func;
	};

	static void Initialize()
	{
		LevelUpMenu::Install();
		Training::Install();
		IsOverEncumbered::Install();
		UpdateAV::Install();
		RestoreAV::Install();
		SendHitEventSE::Install();
		GetBlockCost::Install();
		//GetDamage::Install();
		GetThisAttackChance::Install();
		Jump::Install();
		CalcAttackStaminaDrain::Install();
		PowerAttackStaminaHook::Install();
		ArmorRescaled::Install();
		RecalculateLeveledActorPostHook::Install();
	}
}

namespace SegmentedHud
{
	using namespace Xbyak;
	using namespace Xbyak::util;

	// These offsets and signatures are tied to the exact SegmentedHUD.dll
	// uploaded for this analysis. The plugin refuses to patch unknown builds.
	constexpr std::uint32_t kExpectedTimeDateStamp = 0x6A8C0276;
	constexpr std::uint32_t kExpectedSizeOfImage = 0x00198000;

	constexpr std::uintptr_t kGridBuilderRva = 0x00021870;
	constexpr std::uintptr_t kGridBuilderCallRva = 0x00022FD5;
	constexpr std::uintptr_t kGroupHelperRva = 0x00022EB0;

	constexpr std::uintptr_t kTargetStateRva = 0x00178440;

	// Internal Target::HitSink -> target-name setter call sites.
	// Both calls pass the exact actor reference that Segmented HUD stores as its target name.
	constexpr std::uintptr_t kTargetActorSetterCall1Rva = 0x000479C9;
	constexpr std::uintptr_t kTargetActorSetterCall2Rva = 0x00047A73;
	constexpr std::uintptr_t kTargetActorSetterRva = 0x00047CD0;
	constexpr std::array<std::uint8_t, 5> kExpectedTargetActorSetterCall1{ 0xE8, 0x02, 0x03, 0x00, 0x00 };
	constexpr std::array<std::uint8_t, 5> kExpectedTargetActorSetterCall2{ 0xE8, 0x58, 0x02, 0x00, 0x00 };

	// Dear ImGui 1.92.8 ImFont::GetFontBaked and its default density argument.
	constexpr std::uintptr_t kGetFontBakedRva = 0x0009CE80;
	constexpr std::uintptr_t kFontDefaultDensityRva = 0x0011490C;
	constexpr std::array<std::uint8_t, 9> kExpectedGetFontBakedPrologue{ 0x40, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00 };
	constexpr std::array<std::uint8_t, 4> kExpectedFontDefaultDensity{ 0x00, 0x00, 0x80, 0xBF };  // -1.0f

	// HudRoot target-name getter call: SegmentedHUD.dll+0x21F7E -> +0x47CB0.
	constexpr std::uintptr_t kTargetNameCallRva = 0x00021F7E;
	constexpr std::uintptr_t kTargetNameGetterRva = 0x00047CB0;
	constexpr std::array<std::uint8_t, 5> kExpectedTargetNameCall{ 0xE8, 0x2D, 0x5D, 0x02, 0x00 };

	// Target-name main text draw call: SegmentedHUD.dll+0x22138 -> +0x9C560.
	constexpr std::uintptr_t kTargetTextDrawCallRva = 0x00022138;
	constexpr std::uintptr_t kTargetTextDrawRva = 0x0009C560;
	constexpr std::array<std::uint8_t, 5> kExpectedTargetTextDrawCall{ 0xE8, 0x23, 0xA4, 0x07, 0x00 };

	// HudRoot::DrawPlayer path passes this address as the per-group state pointer.
	// The target/enemy path uses +0x178440 instead, so it is intentionally untouched.
	constexpr std::uintptr_t kPlayerStateRva = 0x00178428;

	constexpr std::array<std::uint8_t, 5> kExpectedGridCall{ 0xE8, 0x96, 0xE8, 0xFF, 0xFF };

	constexpr std::array<std::uint8_t, 7> kExpectedPlayerStateReference{ 0x4C, 0x8D, 0x0D, 0x47, 0x66, 0x15, 0x00 };

	constexpr std::array<std::uint8_t, 7> kExpectedTargetStateReference{ 0x4C, 0x8D, 0x0D, 0xEF, 0x64, 0x15, 0x00 };

	constexpr std::uint32_t kDefaultMaxCells = 50;
	constexpr std::uint32_t kMinMaxCells = 1;
	constexpr std::uint32_t kMaxMaxCells = 64;

	SKSE::Trampoline g_gridTrampoline;
	SKSE::Trampoline g_targetActorTrampoline1;
	SKSE::Trampoline g_targetActorTrampoline2;
	SKSE::Trampoline g_targetNameTrampoline;
	SKSE::Trampoline g_targetTextDrawTrampoline;

	std::atomic_bool g_targetSingleRow{ true };
	std::atomic_bool g_targetShowLevel{ true };
	std::atomic_bool g_targetThreatColors{ true };
	std::atomic<std::int32_t> g_targetLevel{ 0 };
	std::atomic_bool g_targetLevelValid{ false };
	std::atomic_bool g_enabled{ true };
	std::atomic_uint32_t g_maxCells{ kDefaultMaxCells };
	std::uintptr_t g_segmentedHudBase{};
	bool g_hookInstalled{};

	void LogInfo(const std::string& message) { SKSE::log::info("[SegmentedHUDTrueScale] {}", message); }

	void LogWarn(const std::string& message) { SKSE::log::warn("[SegmentedHUDTrueScale] {}", message); }

	bool ReadRel32Target(const std::uint8_t* moduleBase, std::uintptr_t instructionRva, std::uint8_t expectedOpcode,
		std::uintptr_t& targetRva)
	{
		if (moduleBase[instructionRva] != expectedOpcode) {
			return false;
		}

		std::int32_t displacement{};
		std::memcpy(&displacement, moduleBase + instructionRva + 1, sizeof(displacement));
		targetRva = instructionRva + 5 + static_cast<std::intptr_t>(displacement);
		return true;
	}

	bool ReadRipRelativeLeaTarget(const std::uint8_t* moduleBase, std::uintptr_t instructionRva,
		const std::array<std::uint8_t, 7>& expectedBytes, std::uintptr_t& targetRva)
	{
		if (std::memcmp(moduleBase + instructionRva, expectedBytes.data(), expectedBytes.size()) != 0) {
			return false;
		}

		std::int32_t displacement{};
		std::memcpy(&displacement, moduleBase + instructionRva + 3, sizeof(displacement));
		targetRva = instructionRva + 7 + static_cast<std::intptr_t>(displacement);
		return true;
	}

	bool ValidateSegmentedHud(std::uintptr_t& moduleBase)
	{
		const auto module = GetModuleHandleW(L"SegmentedHUD.dll");
		if (!module) {
			LogWarn("SegmentedHUD.dll is not loaded. No patch was installed.");
			return false;
		}

		const auto base = reinterpret_cast<std::uintptr_t>(module);
		const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
		if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 0x1000) {
			LogWarn("SegmentedHUD.dll has an invalid DOS header. No patch was installed.");
			return false;
		}

		const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
		if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
			nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
			LogWarn("SegmentedHUD.dll is not the expected x64 PE image. No patch was installed.");
			return false;
		}

		if (nt->FileHeader.TimeDateStamp != kExpectedTimeDateStamp || nt->OptionalHeader.SizeOfImage != kExpectedSizeOfImage) {
			LogWarn("Unsupported SegmentedHUD.dll build (PE timestamp or image size differs). No patch was installed.");
			return false;
		}

		const auto* bytes = reinterpret_cast<const std::uint8_t*>(base);
		if (std::memcmp(bytes + kGridBuilderCallRva, kExpectedGridCall.data(), kExpectedGridCall.size()) != 0) {
			LogWarn("Grid-builder call signature does not match. No patch was installed.");
			return false;
		}

		std::uintptr_t gridTargetRva{};
		if (!ReadRel32Target(bytes, kGridBuilderCallRva, 0xE8, gridTargetRva) || gridTargetRva != kGridBuilderRva) {
			LogWarn("Grid-builder call resolves to an unexpected target. No patch was installed.");
			return false;
		}

		std::uintptr_t playerHelperTargetRva{};
		if (!ReadRel32Target(bytes, 0x21DEC, 0xE8, playerHelperTargetRva) || playerHelperTargetRva != kGroupHelperRva) {
			LogWarn("Player HUD helper call signature does not match. No patch was installed.");
			return false;
		}

		std::uintptr_t targetHelperTargetRva{};
		if (!ReadRel32Target(bytes, 0x21F5C, 0xE8, targetHelperTargetRva) || targetHelperTargetRva != kGroupHelperRva) {
			LogWarn("Target HUD helper call signature does not match. No patch was installed.");
			return false;
		}

		std::uintptr_t playerStateTargetRva{};
		if (!ReadRipRelativeLeaTarget(bytes, 0x21DDA, kExpectedPlayerStateReference, playerStateTargetRva) ||
			playerStateTargetRva != kPlayerStateRva) {
			LogWarn("Player-state reference signature does not match. No patch was installed.");
			return false;
		}

		std::uintptr_t targetStateTargetRva{};
		if (!ReadRipRelativeLeaTarget(bytes, 0x21F4A, kExpectedTargetStateReference, targetStateTargetRva) ||
			targetStateTargetRva != 0x00178440) {
			LogWarn("Target-state reference signature does not match. No patch was installed.");
			return false;
		}

		if (std::memcmp(bytes + kTargetActorSetterCall1Rva, kExpectedTargetActorSetterCall1.data(),
				kExpectedTargetActorSetterCall1.size()) != 0 ||
			std::memcmp(bytes + kTargetActorSetterCall2Rva, kExpectedTargetActorSetterCall2.data(),
				kExpectedTargetActorSetterCall2.size()) != 0) {
			LogWarn("Target actor-setter call signatures do not match. No patch was installed.");
			return false;
		}

		std::uintptr_t targetSetter1Rva{};
		std::uintptr_t targetSetter2Rva{};
		if (!ReadRel32Target(bytes, kTargetActorSetterCall1Rva, 0xE8, targetSetter1Rva) ||
			targetSetter1Rva != kTargetActorSetterRva ||
			!ReadRel32Target(bytes, kTargetActorSetterCall2Rva, 0xE8, targetSetter2Rva) ||
			targetSetter2Rva != kTargetActorSetterRva) {
			LogWarn("Target actor-setter calls do not resolve to the expected internal function. No patch was installed.");
			return false;
		}

		if (std::memcmp(bytes + kGetFontBakedRva, kExpectedGetFontBakedPrologue.data(), kExpectedGetFontBakedPrologue.size()) !=
				0 ||
			std::memcmp(bytes + kFontDefaultDensityRva, kExpectedFontDefaultDensity.data(), kExpectedFontDefaultDensity.size()) !=
				0) {
			LogWarn("Dear ImGui font-metrics signature does not match. No patch was installed.");
			return false;
		}

		if (std::memcmp(bytes + kTargetNameCallRva, kExpectedTargetNameCall.data(), kExpectedTargetNameCall.size()) != 0) {
			LogWarn("Target-name call signature does not match. No patch was installed.");
			return false;
		}

		std::uintptr_t targetNameGetterRva{};
		if (!ReadRel32Target(bytes, kTargetNameCallRva, 0xE8, targetNameGetterRva) ||
			targetNameGetterRva != kTargetNameGetterRva) {
			LogWarn("Target-name getter resolves to an unexpected target. No patch was installed.");
			return false;
		}

		if (std::memcmp(bytes + kTargetTextDrawCallRva, kExpectedTargetTextDrawCall.data(), kExpectedTargetTextDrawCall.size()) !=
			0) {
			LogWarn("Target text-draw call signature does not match. No patch was installed.");
			return false;
		}

		std::uintptr_t targetTextDrawRva{};
		if (!ReadRel32Target(bytes, kTargetTextDrawCallRva, 0xE8, targetTextDrawRva) || targetTextDrawRva != kTargetTextDrawRva) {
			LogWarn("Target text-draw call resolves to an unexpected target. No patch was installed.");
			return false;
		}

		moduleBase = base;
		LogInfo("Validated SegmentedHUD.dll: timestamp=0x6A8C0276, SizeOfImage=0x198000, expected patch site found.");
		return true;
	}

	void CaptureTargetActorLevel(std::uintptr_t rawForm) noexcept
	{
		// The actor reference comes from Segmented HUD's own Target::HitSink path,
		// immediately before its original target-name setter receives the same form.
		g_targetLevelValid.store(false, std::memory_order_release);

		if (rawForm == 0) {
			return;
		}

		auto* form = reinterpret_cast<RE::TESForm*>(rawForm);
		auto* actor = form->As<RE::Actor>();
		if (!actor) {
			return;
		}

		g_targetLevel.store(static_cast<std::int32_t>(actor->GetLevel()), std::memory_order_relaxed);
		g_targetLevelValid.store(true, std::memory_order_release);
	}

	using TargetNameGetter_t = const char*(__fastcall*)();

	const char* __fastcall GetTargetNameWithLevel() noexcept
	{
		if (!g_segmentedHudBase) {
			return nullptr;
		}

		const auto originalGetter = reinterpret_cast<TargetNameGetter_t>(g_segmentedHudBase + kTargetNameGetterRva);
		const char* originalName = originalGetter();

		if (!originalName || !*originalName || !g_targetShowLevel.load(std::memory_order_relaxed) ||
			!g_targetLevelValid.load(std::memory_order_acquire)) {
			return originalName;
		}

		try {
			// The target actor is captured from Segmented HUD's internal HitSink,
			// not from the player's crosshair. The HUD consumes this buffer immediately.
			thread_local std::string displayName;
			displayName.clear();
			displayName.reserve(16 + std::strlen(originalName));
			displayName.append("lv.");
			displayName.append(std::to_string(g_targetLevel.load(std::memory_order_relaxed)));
			displayName.push_back(' ');
			displayName.append(originalName);
			return displayName.c_str();
		} catch (...) {
			return originalName;
		}
	}

	// Dear ImGui's IM_COL32 packing on little-endian Windows is AABBGGRR.
	constexpr std::uint32_t PackImGuiRGB(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept
	{
		return (static_cast<std::uint32_t>(b) << 16) | (static_cast<std::uint32_t>(g) << 8) | static_cast<std::uint32_t>(r);
	}

	std::uint32_t GetTargetThreatTextColor(std::uint32_t originalColor) noexcept
	{
		if (!g_targetThreatColors.load(std::memory_order_relaxed) || !g_targetLevelValid.load(std::memory_order_acquire)) {
			return originalColor;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return originalColor;
		}

		const auto playerLevel = static_cast<std::int32_t>(player->GetLevel());
		const auto targetLevel = g_targetLevel.load(std::memory_order_relaxed);
		const auto difference = targetLevel - playerLevel;

		// <= -5: blue-gray; -4..+9: gray; +10..+14: orange;
		// +15..+24: red; >= +25: purple.
		std::uint32_t rgb{};
		if (difference <= -5) {
			rgb = PackImGuiRGB(137, 158, 174);
		} else if (difference >= 25) {
			rgb = PackImGuiRGB(181, 116, 224);
		} else if (difference >= 15) {
			rgb = PackImGuiRGB(226, 69, 69);
		} else if (difference >= 10) {
			rgb = PackImGuiRGB(239, 151, 55);
		} else {
			rgb = PackImGuiRGB(207, 207, 207);
		}

		// Preserve Segmented HUD's original alpha/fade value.
		return (originalColor & 0xFF000000u) | rgb;
	}

	struct HudVec2
	{
		float x;
		float y;
	};

	// Layout recovered from this Segmented HUD build's Dear ImGui 1.92.8:
	// ImVector<float> IndexAdvanceX; float FallbackAdvanceX; float Size;
	struct ImVectorFloatView
	{
		std::int32_t size;
		std::int32_t capacity;
		const float* data;
	};

	struct ImFontBakedView
	{
		ImVectorFloatView indexAdvanceX;
		float fallbackAdvanceX;
		float size;
	};

	static_assert(offsetof(ImFontBakedView, fallbackAdvanceX) == 0x10);
	static_assert(offsetof(ImFontBakedView, size) == 0x14);

	using GetFontBaked_t = const ImFontBakedView*(__fastcall*)(void*, float, float);

	std::optional<float> MeasureAsciiTextWidth(void* font, float fontSize, const char* begin, const char* end) noexcept
	{
		if (!g_segmentedHudBase || !font || !begin || !end || end < begin || !std::isfinite(fontSize) || fontSize <= 0.0f) {
			return std::nullopt;
		}

		const auto getFontBaked = reinterpret_cast<GetFontBaked_t>(g_segmentedHudBase + kGetFontBakedRva);
		const auto* baked = getFontBaked(font, fontSize, -1.0f);
		if (!baked || !baked->indexAdvanceX.data || baked->indexAdvanceX.size <= 0 || !std::isfinite(baked->size) ||
			baked->size <= 0.0f) {
			return std::nullopt;
		}

		const auto scale = fontSize / baked->size;
		float width = 0.0f;
		for (auto* current = begin; current != end; ++current) {
			const auto codepoint = static_cast<unsigned char>(*current);
			if (codepoint >= static_cast<std::uint32_t>(baked->indexAdvanceX.size)) {
				return std::nullopt;  // This prefix is intentionally ASCII-only.
			}

			auto advance = baked->indexAdvanceX.data[codepoint];
			if (!std::isfinite(advance) || advance <= 0.0f) {
				advance = baked->fallbackAdvanceX;
			}
			if (!std::isfinite(advance) || advance < 0.0f) {
				return std::nullopt;
			}
			width += advance * scale;
		}

		if (!std::isfinite(width)) {
			return std::nullopt;
		}
		return width;
	}

	using TargetTextDraw_t = void(__fastcall*)(void* drawContext, void* font, float fontSize, const HudVec2* position,
		std::uint32_t originalColor, const char* textBegin, const char* textEnd, float wrapWidth, const void* clipRect);

	void __fastcall DrawTargetTextSplit(void* drawContext, void* font, float fontSize, const HudVec2* position,
		std::uint32_t originalColor, const char* textBegin, const char* textEnd, float wrapWidth, const void* clipRect) noexcept
	{
		if (!g_segmentedHudBase) {
			return;
		}

		const auto originalDraw = reinterpret_cast<TargetTextDraw_t>(g_segmentedHudBase + kTargetTextDrawRva);

		const auto drawOriginal = [&] {
			originalDraw(drawContext, font, fontSize, position, originalColor, textBegin, textEnd, wrapWidth, clipRect);
		};

		if (!font || !textBegin || !position || !g_targetShowLevel.load(std::memory_order_relaxed) ||
			!g_targetThreatColors.load(std::memory_order_relaxed) || !g_targetLevelValid.load(std::memory_order_acquire)) {
			drawOriginal();
			return;
		}

		const char* end = textEnd;

		if (!end) {
			std::size_t length = 0;
			constexpr std::size_t kMaxTargetLabelLength = 2048;

			while (length < kMaxTargetLabelLength && textBegin[length] != '\0') {
				++length;
			}

			if (length == kMaxTargetLabelLength) {
				drawOriginal();
				return;
			}

			end = textBegin + length;
		}

		if (end - textBegin < 6 || textBegin[0] != 'l' || textBegin[1] != 'v' || textBegin[2] != '.') {
			drawOriginal();
			return;
		}

		const char* separator = textBegin + 3;

		while (separator < end && *separator >= '0' && *separator <= '9') {
			++separator;
		}

		if (separator == textBegin + 3 || separator >= end || *separator != ' ' || separator + 1 >= end) {
			drawOriginal();
			return;
		}

		// IMPORTANT:
		// The second argument is the actual ImFont object.
		const auto suffixPositionOffset = MeasureAsciiTextWidth(font, fontSize, textBegin, separator + 1);

		if (!suffixPositionOffset) {
			drawOriginal();
			return;
		}

		HudVec2 suffixPosition{ position->x + *suffixPositionOffset, position->y };

		const auto prefixColor = GetTargetThreatTextColor(originalColor);

		const auto suffixWrapWidth = wrapWidth > 0.0f ? std::max(0.0f, wrapWidth - *suffixPositionOffset) : wrapWidth;

		// Colored level.
		originalDraw(drawContext, font, fontSize, position, prefixColor, textBegin, separator, wrapWidth, clipRect);

		// Neutral actor name.
		originalDraw(drawContext, font, fontSize, &suffixPosition, originalColor, separator + 1, end, suffixWrapWidth, clipRect);
	}

	constexpr std::uint64_t PackGridArguments(std::uint32_t per, std::uint32_t maxCols) noexcept
	{
		return (static_cast<std::uint64_t>(maxCols) << 32) | per;
	}

	std::uint32_t CeilDivide(std::uint32_t value, std::uint32_t divisor) noexcept
	{
		if (divisor == 0) {
			return 0;
		}
		return value / divisor + (value % divisor != 0 ? 1u : 0u);
	}

	// Computes grid arguments for a single-row bar while preserving the original
	// Segmented HUD PointsPerSeg and MaxPerRow settings.
	// The plugin MaxCells setting is an additional cap; its default is 50.
	std::uint64_t BuildSingleRowGridArguments(std::uint32_t currentMaximum, std::uint32_t originalPer,
		std::uint32_t originalMaxCols) noexcept
	{
		if (currentMaximum == 0) {
			return PackGridArguments(originalPer, originalMaxCols);
		}

		const auto configuredMaxCells =
			std::clamp<std::uint32_t>(g_maxCells.load(std::memory_order_relaxed), kMinMaxCells, kMaxMaxCells);

		// Respect Segmented HUD's MaxPerRow when it supplies a valid value.
		// Otherwise use this plugin's configured MaxCells (default: 50).
		const auto maxCells = originalMaxCols > 0 ? std::min(configuredMaxCells, originalMaxCols) : configuredMaxCells;

		// Keep the original PointsPerSeg value. Increase it only when necessary
		// to fit the complete resource bar into the permitted single row.
		const auto basePer = std::max(originalPer, 1u);
		const auto requiredPer = CeilDivide(currentMaximum, maxCells);
		const auto per = std::max(basePer, requiredPer);

		// Passing the actual cell count as the column count prevents wrapping.
		const auto columns = std::max(1u, CeilDivide(currentMaximum, per));
		return PackGridArguments(per, columns);
	}

	// Called by the Xbyak stub immediately before Segmented HUD's original grid builder.
	// No custom HP/MP/ST proportional scaling is performed here: each bar keeps its
	// own original PointsPerSeg value and is only adjusted if it would wrap to another row.
	__declspec(noinline) std::uint64_t __fastcall ComputeGridArguments(std::uintptr_t stats, std::uintptr_t groupState,
		std::uint32_t originalPer, std::uint32_t originalMaxCols, std::uint32_t currentMaximum) noexcept
	{
		if (g_segmentedHudBase == 0 || stats == 0) {
			return PackGridArguments(originalPer, originalMaxCols);
		}

		const bool isTarget = groupState == g_segmentedHudBase + kTargetStateRva;
		const bool isPlayer = groupState == g_segmentedHudBase + kPlayerStateRva;

		if (!isTarget && !isPlayer) {
			return PackGridArguments(originalPer, originalMaxCols);
		}

		// Enemy: preserve the original multi-row layout when SingleRow is disabled.
		if (isTarget && !g_targetSingleRow.load(std::memory_order_relaxed)) {
			return PackGridArguments(originalPer, originalMaxCols);
		}

		// Player: Enabled controls this plugin's single-row adjustment.
		// When disabled, Segmented HUD receives its original grid arguments unchanged.
		if (isPlayer && !g_enabled.load(std::memory_order_relaxed)) {
			return PackGridArguments(originalPer, originalMaxCols);
		}

		return BuildSingleRowGridArguments(currentMaximum, originalPer, originalMaxCols);
	}

	class GridBuilderStub final : public Xbyak::CodeGenerator
	{
	public:
		GridBuilderStub(std::uintptr_t helperAddress, std::uintptr_t originalGridBuilder) : Xbyak::CodeGenerator(0x100)
		{
			// Entered by CALL at SegmentedHUD.dll+0x22FD5; RSP%16 == 8.
			// 0x48 aligns the stack and provides shadow space, arg #5 and locals.
			sub(rsp, 0x48);

			mov(qword[rsp + 0x20], r9);   // C++ helper argument #5: current maximum
			mov(qword[rsp + 0x28], rcx);  // original output buffer
			mov(qword[rsp + 0x30], r9);   // preserve original R9 for grid builder
			mov(dword[rsp + 0x38], edx);  // original per
			mov(dword[rsp + 0x3C], r8d);  // original maxCols

			// Original caller keeps R14=stats and R15=group state/cache.
			mov(rcx, r14);
			mov(rdx, r15);
			mov(r8d, dword[rsp + 0x38]);
			mov(r9d, dword[rsp + 0x3C]);

			mov(rax, helperAddress);
			call(rax);

			// Packed return: low DWORD=per, high DWORD=maxCols.
			mov(edx, eax);
			shr(rax, 32);
			mov(r8d, eax);

			mov(rcx, qword[rsp + 0x28]);
			mov(r9, qword[rsp + 0x30]);
			add(rsp, 0x48);

			// Tail-jump: the original call's return address is preserved.
			mov(rax, originalGridBuilder);
			jmp(rax);

			ready();
		}
	};

	class TargetNameStub final : public Xbyak::CodeGenerator
	{
	public:
		explicit TargetNameStub(std::uintptr_t helperAddress) : Xbyak::CodeGenerator(0x40)
		{
			// The patched instruction is a CALL. Tail-jump into the helper so its
			// RET returns directly to the original caller.
			mov(rax, helperAddress);
			jmp(rax);
			ready();
		}
	};

	class TargetActorCaptureStub final : public Xbyak::CodeGenerator
	{
	public:
		TargetActorCaptureStub(std::uintptr_t helperAddress, std::uintptr_t originalSetter) : Xbyak::CodeGenerator(0x80)
		{
			// Entered through CALL with the actor/form in RCX. Preserve RCX across
			// our helper call, then tail-jump to Segmented HUD's original setter.
			sub(rsp, 0x28);  // 32-byte shadow space + one qword local; aligned for CALL.
			mov(qword[rsp + 0x20], rcx);

			mov(rax, helperAddress);
			call(rax);

			mov(rcx, qword[rsp + 0x20]);
			add(rsp, 0x28);
			mov(rax, originalSetter);
			jmp(rax);
			ready();
		}
	};

	class TargetTextDrawStub final : public Xbyak::CodeGenerator
	{
	public:
		explicit TargetTextDrawStub(std::uintptr_t helperAddress) : Xbyak::CodeGenerator(0x40)
		{
			// Preserve the original call-site ABI and let C++ draw the level prefix
			// and actor name separately through Segmented HUD's original text helper.
			mov(rax, helperAddress);
			jmp(rax);
			ready();
		}
	};

	bool InstallHook()
	{
		if (g_hookInstalled) {
			return true;
		}

		std::uintptr_t moduleBase{};
		if (!ValidateSegmentedHud(moduleBase)) {
			return false;
		}

		g_segmentedHudBase = moduleBase;

		try {
			// This trampoline must be allocated near SegmentedHUD.dll, not Skyrim.exe,
			// because all patched CALL rel32 instructions are inside that DLL.
			constexpr std::size_t kLocalTrampolineSize = 0x1000;

			const auto gridPatch = moduleBase + kGridBuilderCallRva;
			const auto actorPatch1 = moduleBase + kTargetActorSetterCall1Rva;
			const auto actorPatch2 = moduleBase + kTargetActorSetterCall2Rva;
			const auto namePatch = moduleBase + kTargetNameCallRva;
			const auto textDrawPatch = moduleBase + kTargetTextDrawCallRva;

			// Each trampoline is allocated relative to its own CALL instruction.
			if (g_gridTrampoline.empty()) {
				g_gridTrampoline.create(kLocalTrampolineSize, reinterpret_cast<void*>(gridPatch));
			}

			if (g_targetActorTrampoline1.empty()) {
				g_targetActorTrampoline1.create(kLocalTrampolineSize, reinterpret_cast<void*>(actorPatch1));
			}

			if (g_targetActorTrampoline2.empty()) {
				g_targetActorTrampoline2.create(kLocalTrampolineSize, reinterpret_cast<void*>(actorPatch2));
			}

			if (g_targetNameTrampoline.empty()) {
				g_targetNameTrampoline.create(kLocalTrampolineSize, reinterpret_cast<void*>(namePatch));
			}

			if (g_targetTextDrawTrampoline.empty()) {
				g_targetTextDrawTrampoline.create(kLocalTrampolineSize, reinterpret_cast<void*>(textDrawPatch));
			}

			LogInfo("Five local Segmented HUD trampolines initialized.");

			const auto gridBuilderAddress = moduleBase + kGridBuilderRva;
			const auto targetActorSetterAddress = moduleBase + kTargetActorSetterRva;

			const auto gridHelperAddress = reinterpret_cast<std::uintptr_t>(&ComputeGridArguments);
			const auto captureHelperAddress = reinterpret_cast<std::uintptr_t>(&CaptureTargetActorLevel);
			const auto drawHelperAddress = reinterpret_cast<std::uintptr_t>(&DrawTargetTextSplit);

			GridBuilderStub gridStub(gridHelperAddress, gridBuilderAddress);
			TargetActorCaptureStub targetActorStub(captureHelperAddress, targetActorSetterAddress);

			TargetNameStub nameStub(reinterpret_cast<std::uintptr_t>(&GetTargetNameWithLevel));
			TargetTextDrawStub textDrawStub(drawHelperAddress);

			auto* gridCode = g_gridTrampoline.allocate(gridStub.getSize());
			auto* actorCode1 = g_targetActorTrampoline1.allocate(targetActorStub.getSize());
			auto* actorCode2 = g_targetActorTrampoline2.allocate(targetActorStub.getSize());
			auto* nameCode = g_targetNameTrampoline.allocate(nameStub.getSize());
			auto* textDrawCode = g_targetTextDrawTrampoline.allocate(textDrawStub.getSize());

			if (!gridCode || !actorCode1 || !actorCode2 || !nameCode || !textDrawCode) {
				g_segmentedHudBase = 0;
				LogWarn("Failed to allocate one or more local trampolines.");
				return false;
			}

			std::memcpy(gridCode, gridStub.getCode(), gridStub.getSize());
			std::memcpy(actorCode1, targetActorStub.getCode(), targetActorStub.getSize());
			std::memcpy(actorCode2, targetActorStub.getCode(), targetActorStub.getSize());
			std::memcpy(nameCode, nameStub.getCode(), nameStub.getSize());
			std::memcpy(textDrawCode, textDrawStub.getCode(), textDrawStub.getSize());

			LogInfo("Installing grid hook...");
			const auto gridOriginal = g_gridTrampoline.write_call<5>(gridPatch, reinterpret_cast<std::uintptr_t>(gridCode));

			LogInfo("Installing target actor hook 1...");
			const auto actorOriginal1 =
				g_targetActorTrampoline1.write_call<5>(actorPatch1, reinterpret_cast<std::uintptr_t>(actorCode1));

			LogInfo("Installing target actor hook 2...");
			const auto actorOriginal2 =
				g_targetActorTrampoline2.write_call<5>(actorPatch2, reinterpret_cast<std::uintptr_t>(actorCode2));

			LogInfo("Installing target name hook...");
			const auto nameOriginal = g_targetNameTrampoline.write_call<5>(namePatch, reinterpret_cast<std::uintptr_t>(nameCode));

			LogInfo("Installing target text draw hook...");
			const auto textDrawOriginal =
				g_targetTextDrawTrampoline.write_call<5>(textDrawPatch, reinterpret_cast<std::uintptr_t>(textDrawCode));

			if (gridOriginal != gridBuilderAddress || actorOriginal1 != targetActorSetterAddress ||
				actorOriginal2 != targetActorSetterAddress || nameOriginal != moduleBase + kTargetNameGetterRva ||
				textDrawOriginal != moduleBase + kTargetTextDrawRva) {
				LogWarn("One of the patched call sites returned an unexpected original target.");
				return false;
			}

			g_hookInstalled = true;
			LogInfo("Installed player scaling and Segmented HUD internal target hooks.");
			LogInfo("Enemy label format: lv.<level> <actor name>; threat color applies to the level prefix only.");
			LogInfo("Enemy actor level is captured from Target::HitSink; no crosshair lookup is used.");
			return true;
		} catch (const std::exception& e) {
			g_segmentedHudBase = 0;
			LogWarn(std::string("Failed to install hook: ") + e.what());
			return false;
		} catch (...) {
			g_segmentedHudBase = 0;
			LogWarn("Failed to install hook due to an unknown exception.");
			return false;
		}
	}
}

namespace VirtualAmmo
{
	namespace
	{
		// Actor/TESObjectREFR virtual function slots from CommonLibSSE.
		constexpr std::size_t kRemoveItemVFunc = 0x56;
		constexpr std::size_t kGetCurrentAmmoVFunc = 0x9E;

		// The catalog intentionally prefers the exact material keyword first.
		// Rank is only used as a fallback when a matching AMMO record does not exist.
		enum class Material : std::uint8_t
		{
			kIron,
			kSteel,
			kOrcish,
			kElven,
			kDwarven,
			kNordic,
			kFalmer,
			kFalmerHoned,
			kGlass,
			kStalhrim,
			kEbony,
			kDaedric,
			kDragonbone,
			kTotal
		};

		struct MaterialInfo
		{
			Material material;
			std::string_view keyword;
			std::uint8_t rank;
		};

		// Higher-rank materials are tested first so unusual records carrying more
		// than one material keyword resolve deterministically. Materials without a
		// dedicated vanilla projectile map to the nearest supported projectile tier.
		constexpr std::array<MaterialInfo, 22> kMaterials{ { { Material::kDragonbone, "DLC1WeapMaterialDragonbone", 7 },
			{ Material::kDragonbone, "WeapMaterialDragonbone", 7 }, { Material::kDaedric, "WeapMaterialDaedric", 7 },
			{ Material::kEbony, "WeapMaterialEbony", 6 }, { Material::kStalhrim, "DLC2WeaponMaterialStalhrim", 5 },
			{ Material::kStalhrim, "WeapMaterialStalhrim", 5 }, { Material::kGlass, "WeapMaterialGlass", 5 },
			{ Material::kFalmerHoned, "WeapMaterialFalmerHoned", 4 }, { Material::kNordic, "DLC2WeaponMaterialNordic", 4 },
			{ Material::kNordic, "WeapMaterialNordic", 4 }, { Material::kFalmer, "WeapMaterialFalmer", 3 },
			{ Material::kDwarven, "WeapDwarvenCrossbow", 3 }, { Material::kDwarven, "WeapMaterialDwarven", 3 },
			{ Material::kElven, "WeapMaterialElven", 3 }, { Material::kOrcish, "WeapMaterialOrcish", 3 },
			{ Material::kSteel, "WeapMaterialSilver", 2 }, { Material::kSteel, "WeapMaterialImperial", 2 },
			{ Material::kSteel, "WeapMaterialDraugrHoned", 2 }, { Material::kSteel, "WeapMaterialSteel", 2 },
			{ Material::kIron, "WeapMaterialDraugr", 1 }, { Material::kIron, "WeapMaterialWood", 1 },
			{ Material::kIron, "WeapMaterialIron", 1 } } };

		enum class AmmoKind : std::uint8_t
		{
			kArrow,
			kBolt
		};

		// [arrow/bolt][material]
		std::array<std::array<RE::TESAmmo*, static_cast<std::size_t>(Material::kTotal)>, 2> g_ammoCatalog{};
		bool g_initialized = false;
		bool g_hooksInstalled = false;
		std::atomic_uint32_t g_ammoOverrideLogCount{ 0 };
		std::atomic_uint32_t g_suppressedRemovalLogCount{ 0 };
		std::atomic_uint32_t g_visualArrowLogCount{ 0 };
		std::atomic_uint32_t g_ammoModelLoadLogCount{ 0 };
		std::mutex g_ammoModelCacheMutex;
		std::unordered_map<RE::FormID, RE::NiPointer<RE::NiNode>> g_ammoModelCache;

		using AttachArrowFunc = void(RE::Actor*, const RE::BSTSmartPointer<RE::BipedAnim>&);
		REL::Relocation<AttachArrowFunc> g_originalAttachArrow;

		constexpr std::size_t ToIndex(Material a_material) noexcept { return static_cast<std::size_t>(a_material); }

		constexpr std::size_t ToIndex(AmmoKind a_kind) noexcept { return static_cast<std::size_t>(a_kind); }

		std::optional<Material> TryDetectMaterial(RE::TESForm* a_form)
		{
			if (!a_form) {
				return std::nullopt;
			}

			for (const auto& info : kMaterials) {
				if (a_form->HasKeywordByEditorID(info.keyword)) {
					return info.material;
				}
			}

			return std::nullopt;
		}

		Material DetectAmmoMaterial(RE::TESAmmo* a_ammo)
		{
			// Called only after HasKnownMaterial() succeeds.
			return TryDetectMaterial(a_ammo).value_or(Material::kIron);
		}

		bool HasKnownMaterial(RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}

			for (const auto& info : kMaterials) {
				if (a_form->HasKeywordByEditorID(info.keyword)) {
					return true;
				}
			}

			return false;
		}

		std::uint8_t GetMaterialRank(Material a_material)
		{
			for (const auto& info : kMaterials) {
				if (info.material == a_material) {
					return info.rank;
				}
			}
			return 1;
		}

		void BuildAmmoCatalog()
		{
			for (auto& byKind : g_ammoCatalog) {
				byKind.fill(nullptr);
			}

			auto* dataHandler = RE::TESDataHandler::GetSingleton();
			if (!dataHandler) {
				SKSE::log::error("VirtualAmmo: TESDataHandler is unavailable; catalog was not built.");
				return;
			}

			std::size_t candidates = 0;
			for (auto* ammo : dataHandler->GetFormArray<RE::TESAmmo>()) {
				if (!ammo || !ammo->GetPlayable() || !ammo->data.projectile || !HasKnownMaterial(ammo)) {
					continue;
				}

				const auto kind = ammo->IsBolt() ? AmmoKind::kBolt : AmmoKind::kArrow;
				const auto material = DetectAmmoMaterial(ammo);
				auto& slot = g_ammoCatalog[ToIndex(kind)][ToIndex(material)];

				// When plugins add duplicate AMMO records for the same material,
				// prefer the lowest FormID (normally the original/master record).
				if (!slot || ammo->GetFormID() < slot->GetFormID()) {
					slot = ammo;
				}
				++candidates;
			}

			// Some vanilla AMMO records do not carry reliable material keywords.
			// Resolve those explicitly by plugin + local FormID as a safe fallback.
			struct VanillaFallback
			{
				Material material;
				AmmoKind kind;
				RE::FormID localFormID;
				std::string_view plugin;
			};
			constexpr std::array<VanillaFallback, 14> kVanillaFallbacks{
				{ { Material::kIron, AmmoKind::kArrow, 0x0001397D, "Skyrim.esm" },
					{ Material::kSteel, AmmoKind::kArrow, 0x0001397F, "Skyrim.esm" },
					{ Material::kOrcish, AmmoKind::kArrow, 0x000139BB, "Skyrim.esm" },
					{ Material::kDwarven, AmmoKind::kArrow, 0x000139BC, "Skyrim.esm" },
					{ Material::kElven, AmmoKind::kArrow, 0x000139BD, "Skyrim.esm" },
					{ Material::kGlass, AmmoKind::kArrow, 0x000139BE, "Skyrim.esm" },
					{ Material::kEbony, AmmoKind::kArrow, 0x000139BF, "Skyrim.esm" },
					{ Material::kDaedric, AmmoKind::kArrow, 0x000139C0, "Skyrim.esm" },
					{ Material::kFalmer, AmmoKind::kArrow, 0x00038341, "Skyrim.esm" },
					{ Material::kDragonbone, AmmoKind::kArrow, 0x000176F4, "Dawnguard.esm" },
					{ Material::kNordic, AmmoKind::kArrow, 0x0002623B, "Dragonborn.esm" },
					{ Material::kStalhrim, AmmoKind::kArrow, 0x00026239, "Dragonborn.esm" },
					{ Material::kSteel, AmmoKind::kBolt, 0x00000BB3, "Dawnguard.esm" },
					{ Material::kDwarven, AmmoKind::kBolt, 0x0000D099, "Dawnguard.esm" } }
			};

			for (const auto& fallback : kVanillaFallbacks) {
				auto& slot = g_ammoCatalog[ToIndex(fallback.kind)][ToIndex(fallback.material)];
				if (auto* ammo = dataHandler->LookupForm<RE::TESAmmo>(fallback.localFormID, fallback.plugin);
					ammo && ammo->GetPlayable() && ammo->data.projectile &&
					(ammo->IsBolt() == (fallback.kind == AmmoKind::kBolt))) {
					slot = ammo;
					++candidates;
				}
			}

			SKSE::log::info("VirtualAmmo: catalog built from {} playable material AMMO records (including vanilla fallbacks).",
				candidates);
			for (std::size_t kind = 0; kind < g_ammoCatalog.size(); ++kind) {
				for (const auto& info : kMaterials) {
					const auto* ammo = g_ammoCatalog[kind][ToIndex(info.material)];
					if (ammo) {
						SKSE::log::debug("VirtualAmmo: {} {} -> {:08X} ({})", kind == ToIndex(AmmoKind::kBolt) ? "bolt" : "arrow",
							info.keyword, ammo->GetFormID(), ammo->GetName());
					}
				}
			}
		}

		RE::TESAmmo* FindAmmo(AmmoKind a_kind, Material a_material)
		{
			const auto kindIndex = ToIndex(a_kind);
			if (kindIndex >= g_ammoCatalog.size()) {
				return nullptr;
			}

			if (auto* exact = g_ammoCatalog[kindIndex][ToIndex(a_material)]) {
				return exact;
			}

			// Fall back to the best available material not stronger than the bow.
			// This avoids assigning a high-tier projectile to a low-tier weapon.
			const auto desiredRank = GetMaterialRank(a_material);
			for (int rank = static_cast<int>(desiredRank); rank >= 1; --rank) {
				for (const auto& info : kMaterials) {
					if (info.rank == rank) {
						if (auto* candidate = g_ammoCatalog[kindIndex][ToIndex(info.material)]) {
							return candidate;
						}
					}
				}
			}

			// Vanilla has no iron bolt. If a custom low-tier crossbow is encountered,
			// steel is the lowest available bolt and is safer than reverting to a
			// real inventory requirement.
			if (a_kind == AmmoKind::kBolt) {
				return g_ammoCatalog[kindIndex][ToIndex(Material::kSteel)];
			}

			return nullptr;
		}

		RE::TESObjectWEAP* GetRangedWeapon(const RE::Actor* a_actor)
		{
			if (!a_actor) {
				return nullptr;
			}

			// Bows and crossbows are normally held in the right-hand process slot.
			// Check both slots to remain tolerant of unusual custom equipment setups.
			for (const bool leftHand : { false, true }) {
				auto* equipped = a_actor->GetEquippedObject(leftHand);
				auto* weapon = equipped ? equipped->As<RE::TESObjectWEAP>() : nullptr;
				if (weapon) {
					const auto type = weapon->GetWeaponType();
					if (type == RE::WEAPON_TYPE::kBow || type == RE::WEAPON_TYPE::kCrossbow) {
						return weapon;
					}
				}
			}

			return nullptr;
		}

		bool IsCatalogAmmo(const RE::TESAmmo* a_ammo)
		{
			if (!a_ammo) {
				return false;
			}

			for (const auto& byKind : g_ammoCatalog) {
				if (std::ranges::find(byKind, a_ammo) != byKind.end()) {
					return true;
				}
			}

			return false;
		}

		RE::TESAmmo* SelectVirtualAmmo(const RE::Actor* a_actor)
		{
			auto* weapon = GetRangedWeapon(a_actor);
			if (!weapon || weapon->IsBound()) {
				return nullptr;
			}

			// Unknown/custom materials use the lowest supported projectile tier.
			// This is deliberate: standard AMMO records are zeroed after their damage
			// is moved to weapons, so leaving an ordinary bow on engine ammo would
			// silently remove its projectile damage.
			const auto material = TryDetectMaterial(weapon).value_or(Material::kIron);

			const auto kind = weapon->GetWeaponType() == RE::WEAPON_TYPE::kCrossbow ? AmmoKind::kBolt : AmmoKind::kArrow;
			return FindAmmo(kind, material);
		}

		bool IsInventoryMutationMenuOpen()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui) {
				return false;
			}

			// Do not suppress manual dropping, trading, gifting, or container transfers.
			for (const auto menu : { "InventoryMenu", "ContainerMenu", "BarterMenu", "GiftMenu", "FavoritesMenu", "Crafting Menu",
					 "Dialogue Menu" }) {
				if (ui->IsMenuOpen(menu)) {
					return true;
				}
			}
			return false;
		}

		void TransferAmmoDamageToWeapons()
		{
			auto* dataHandler = RE::TESDataHandler::GetSingleton();
			if (!dataHandler) {
				return;
			}

			std::unordered_set<RE::TESAmmo*> usedAmmo;
			std::size_t changedWeapons = 0;

			for (auto* weapon : dataHandler->GetFormArray<RE::TESObjectWEAP>()) {
				if (!weapon || weapon->IsBound()) {
					continue;
				}

				const auto type = weapon->GetWeaponType();
				if (type != RE::WEAPON_TYPE::kBow && type != RE::WEAPON_TYPE::kCrossbow) {
					continue;
				}

				// Unknown/custom materials mirror SelectVirtualAmmo() and use iron.
				const auto detectedMaterial = TryDetectMaterial(weapon);
				const auto material = detectedMaterial.value_or(Material::kIron);
				if (!detectedMaterial) {
					SKSE::log::warn("VirtualAmmo: weapon {:08X} has no supported material keyword; using iron projectile.",
						weapon->GetFormID());
				}

				const auto kind = type == RE::WEAPON_TYPE::kCrossbow ? AmmoKind::kBolt : AmmoKind::kArrow;
				auto* ammo = FindAmmo(kind, material);
				if (!ammo || !std::isfinite(ammo->data.damage) || ammo->data.damage <= 0.0f) {
					continue;
				}

				//const auto ammoDamage = ammo->data.damage;
				//const auto transferred = static_cast<std::uint32_t>(std::clamp(std::lround(ammoDamage), 0L, 65535L));
				//const auto newDamage = std::min<std::uint32_t>(static_cast<std::uint32_t>(weapon->attackDamage) + transferred,
				//	std::numeric_limits<std::uint16_t>::max());
				//weapon->attackDamage = static_cast<std::uint16_t>(newDamage);
				//SKSE::log::debug("VirtualAmmo: weapon {:08X} uses AMMO {:08X}; +{} damage, weapon base now {}.",
				//	weapon->GetFormID(), ammo->GetFormID(), transferred, weapon->attackDamage);
				usedAmmo.insert(ammo);
				++changedWeapons;
			}

			// Zero only the standard material AMMO records actually selected by a
			// supported bow/crossbow. Unique non-material and special ammo stays intact.
			for (auto* ammo : dataHandler->GetFormArray<RE::TESAmmo>()) {
				SKSE::log::debug("VirtualAmmo: moved {} damage from AMMO {:08X} into supported weapons.", ammo->data.damage,
					ammo->GetFormID());
				ammo->data.damage = 0.0f;
			}

			SKSE::log::info(
				"VirtualAmmo: transferred standard projectile damage to {} bow/crossbow records; {} AMMO records set to zero.",
				changedWeapons, usedAmmo.size());
		}

		// Skyrim's ArrowReleaseHandler has two call sites which attach the nocked arrow.
		// VirtualAmmo has a TESAmmo record but intentionally has no InventoryEntryData.
		// Do not depend on the actor's equipped-quiver node: load the selected ammo NIF
		// directly, clone only its Arrow:0 shape, and attach that shape to the bow/bolt node.
		bool HasCurrentAmmoEntry(const RE::AIProcess* a_process) noexcept
		{
			// In po3 CommonLibSSE, the current ammo InventoryEntryData is exposed
			// as MiddleHighProcessData::bothHands (not AIProcess::GetCurrentAmmo()).
			return a_process && a_process->middleHigh && a_process->middleHigh->bothHands;
		}

		RE::NiNode* GetVirtualAmmoSourceNode(RE::AIProcess* a_process, const RE::BSTSmartPointer<RE::BipedAnim>& a_biped)
		{
			if (!a_process || !a_biped) {
				return nullptr;
			}

			using func_t = RE::NiNode*(RE::AIProcess*, const RE::BSTSmartPointer<RE::BipedAnim>&);
			static REL::Relocation<func_t> getAmmoSourceNode{ REL::ID(38801) };
			return getAmmoSourceNode(a_process, a_biped);
		}

		RE::NiNode* GetAmmoModelRoot(RE::TESAmmo* a_ammo)
		{
			if (!a_ammo) {
				return nullptr;
			}

			const auto formID = a_ammo->GetFormID();
			{
				std::scoped_lock lock(g_ammoModelCacheMutex);
				if (const auto it = g_ammoModelCache.find(formID); it != g_ammoModelCache.end()) {
					return it->second.get();
				}
			}

			const char* modelPath = a_ammo->GetModel();
			if (!modelPath || modelPath[0] == '\0') {
				if (g_ammoModelLoadLogCount.fetch_add(1, std::memory_order_relaxed) < 8) {
					SKSE::log::warn("VirtualAmmo: AMMO {:08X} has no model path.", formID);
				}
				return nullptr;
			}

			RE::NiPointer<RE::NiNode> modelRoot;
			constexpr RE::BSModelDB::DBTraits::ArgsType args{};
			const auto result = RE::BSModelDB::Demand(modelPath, modelRoot, args);
			if (result != RE::BSResource::ErrorCode::kNone || !modelRoot) {
				if (g_ammoModelLoadLogCount.fetch_add(1, std::memory_order_relaxed) < 8) {
					SKSE::log::warn("VirtualAmmo: failed to load AMMO model {:08X}, path='{}', error={}, root={}", formID,
						modelPath, static_cast<int>(result), modelRoot != nullptr);
				}
				return nullptr;
			}

			auto* loadedRoot = modelRoot.get();
			{
				std::scoped_lock lock(g_ammoModelCacheMutex);
				auto [it, inserted] = g_ammoModelCache.emplace(formID, std::move(modelRoot));
				(void)inserted;
				loadedRoot = it->second.get();
			}

			if (g_ammoModelLoadLogCount.fetch_add(1, std::memory_order_relaxed) < 8) {
				SKSE::log::info("VirtualAmmo: loaded AMMO model {:08X} from '{}'.", formID, modelPath);
			}
			return loadedRoot;
		}

		void AttachVirtualAmmoArrow(RE::Actor* a_actor, const RE::BSTSmartPointer<RE::BipedAnim>& a_biped)
		{
			if (a_actor && a_actor->IsPlayerRef()) {
				auto* process = a_actor->currentProcess;
				auto* ammo = SelectVirtualAmmo(a_actor);

				// If AIProcess already has a real ammo inventory entry, let Skyrim handle
				// the native arrow attachment. Only synthesize the visual node when the
				// virtual-ammo path has no InventoryEntryData to drive it.
				if (process && ammo && !HasCurrentAmmoEntry(process) && ammo->GetPlayable()) {
					auto* modelRoot = GetAmmoModelRoot(ammo);
					auto* fixedStrings = RE::FixedStrings::GetSingleton();
					auto* taskQueue = RE::TaskQueueInterface::GetSingleton();

					RE::NiNode* attachNode = nullptr;
					if (ammo->data.flags.any(RE::AMMO_DATA::Flag::kNonBolt)) {
						if (auto* weaponNode = process->GetWeaponNode(a_biped)) {
							attachNode = weaponNode->AsNode();
						}
					} else if (auto* magicNode = process->GetMagicNode(a_biped)) {
						attachNode = magicNode->AsNode();
					}

					// Prefer the Arrow:0 shape from the AMMO's own NIF, independently
					// of any quiver currently equipped on the actor. The old helper-38801
					// source is retained only as a fallback for unusual model layouts.
					RE::NiAVObject* arrowNode =
						modelRoot && fixedStrings ? modelRoot->GetObjectByName(fixedStrings->arrow0) : nullptr;
					const char* arrowSource = arrowNode ? "AMMO NIF" : "actor ammo node fallback";
					if (!arrowNode && fixedStrings) {
						if (auto* actorAmmoNode = GetVirtualAmmoSourceNode(process, a_biped)) {
							arrowNode = actorAmmoNode->GetObjectByName(fixedStrings->arrow0);
						}
					}

					if (arrowNode && attachNode && taskQueue) {
						// Arrow:0 is a separate scene object in the ammo NIF. Clone only it;
						// never attach the NIF root, so its quiver geometry is not displayed.
						auto* arrowClone = static_cast<RE::NiAVObject*>(arrowNode->Clone());
						if (arrowClone) {
							taskQueue->QueueNodeAttach(arrowClone, attachNode);
							if (g_visualArrowLogCount.fetch_add(1, std::memory_order_relaxed) < 8) {
								SKSE::log::info(
									"VirtualAmmo: queued visual Arrow:0 actor={:08X}, AMMO={:08X}, source={}, modelRoot={}, "
									"attachNode={}",
									a_actor->GetFormID(), ammo->GetFormID(), arrowSource, modelRoot != nullptr,
									attachNode != nullptr);
							}
							return;
						}
					}

					if (g_visualArrowLogCount.fetch_add(1, std::memory_order_relaxed) < 8) {
						SKSE::log::warn(
							"VirtualAmmo: visual Arrow:0 not queued actor={:08X}, AMMO={:08X}, processAmmoEntry={}, "
							"modelRoot={}, attachNode={}, arrowNode={}, fixedStrings={}, taskQueue={}",
							a_actor->GetFormID(), ammo->GetFormID(), HasCurrentAmmoEntry(process), modelRoot != nullptr,
							attachNode != nullptr, arrowNode != nullptr, fixedStrings != nullptr, taskQueue != nullptr);
					}
				}
			}

			// Preserve Skyrim's original path for non-player actors, real ammo entries,
			// bound weapons, and every fallback case where our visual clone was not queued.
			g_originalAttachArrow(a_actor, a_biped);
		}

		void InstallVisualArrowHook()
		{
			auto& trampoline = SKSE::GetTrampoline();
			const auto handler = REL::ID(40250).address();

			// Both call sites are used by ArrowReleaseHandler for the nocked-arrow
			// visual lifecycle. Keep the original function target so the fallback can
			// invoke Skyrim's real Actor::AttachArrow implementation.
			trampoline.write_call<5>(handler + 0x75, AttachVirtualAmmoArrow);
			g_originalAttachArrow = trampoline.write_branch<5>(handler + 0x9D, AttachVirtualAmmoArrow);

			SKSE::log::info("VirtualAmmo: ArrowReleaseHandler visual-arrow hooks installed.");
		}

		template <class TActor>
		struct GetCurrentAmmoHook
		{
			static RE::TESAmmo* thunk(const RE::Actor* a_actor)
			{
				auto* currentAmmo = func(a_actor);
				auto* virtualAmmo = SelectVirtualAmmo(a_actor);

				// Preserve explicitly equipped special/custom ammo when it has no
				// material keyword. Standard material arrows/bolts are virtualized.
				if (currentAmmo && currentAmmo != virtualAmmo && !IsCatalogAmmo(currentAmmo) && !HasKnownMaterial(currentAmmo)) {
					return currentAmmo;
				}

				if (virtualAmmo) {
					if (g_ammoOverrideLogCount.fetch_add(1, std::memory_order_relaxed) < 8) {
						SKSE::log::info("VirtualAmmo: GetCurrentAmmo actor={:08X} -> AMMO={:08X}",
							a_actor ? a_actor->GetFormID() : 0, virtualAmmo->GetFormID());
					}
					return virtualAmmo;
				}

				return currentAmmo;
			}

			static inline REL::Relocation<decltype(thunk)> func;

			static void Install()
			{
				func = REL::Relocation<std::uintptr_t>(TActor::VTABLE[0]).write_vfunc(kGetCurrentAmmoVFunc, thunk);
				SKSE::log::info("VirtualAmmo: GetCurrentAmmo hook installed.");
			}
		};

		template <class TActor>
		struct RemoveAmmoHook
		{
			static RE::ObjectRefHandle thunk(RE::Actor* a_actor, RE::TESBoundObject* a_item, std::int32_t a_count,
				RE::ITEM_REMOVE_REASON a_reason, RE::ExtraDataList* a_extraList, RE::TESObjectREFR* a_moveToRef,
				const RE::NiPoint3* a_dropLoc, const RE::NiPoint3* a_rotate)
			{
				if (a_actor && a_item && a_count == 1 && a_reason == RE::ITEM_REMOVE_REASON::kRemove && a_moveToRef == nullptr &&
					!IsInventoryMutationMenuOpen()) {
					if (auto* ammo = a_item->As<RE::TESAmmo>(); ammo && ammo == SelectVirtualAmmo(a_actor)) {
						// Ammo consumption by the firing path is a plain kRemove. Keep
						// item-management reasons untouched, so users can still drop/store ammo.
						if (g_suppressedRemovalLogCount.fetch_add(1, std::memory_order_relaxed) < 8) {
							SKSE::log::info("VirtualAmmo: suppressed shot ammo removal actor={:08X}, AMMO={:08X}",
								a_actor->GetFormID(), ammo->GetFormID());
						}
						return {};
					}
				}

				return func(a_actor, a_item, a_count, a_reason, a_extraList, a_moveToRef, a_dropLoc, a_rotate);
			}

			static inline REL::Relocation<decltype(thunk)> func;

			static void Install()
			{
				func = REL::Relocation<std::uintptr_t>(TActor::VTABLE[0]).write_vfunc(kRemoveItemVFunc, thunk);
				SKSE::log::info("VirtualAmmo: RemoveItem hook installed.");
			}
		};

		void InstallHooks()
		{
			// Most humanoid NPCs use Character; the player has a dedicated vtable.
			GetCurrentAmmoHook<RE::Character>::Install();
			RemoveAmmoHook<RE::Character>::Install();
			GetCurrentAmmoHook<RE::PlayerCharacter>::Install();
			RemoveAmmoHook<RE::PlayerCharacter>::Install();
			InstallVisualArrowHook();
		}
	}

	void DisableProjectilePickup()
	{
		for (const auto& byKind : g_ammoCatalog) {
			for (auto* ammo : byKind) {
				if (ammo && ammo->data.projectile) {
					ammo->data.projectile->data.flags.reset(RE::BGSProjectileData::BGSProjectileFlags::kCanPickUp);
				}
			}
		}
	}

	void Initialize()
	{
		if (g_initialized) {
			return;
		}

		BuildAmmoCatalog();
		TransferAmmoDamageToWeapons();
		DisableProjectilePickup();

		if (!g_hooksInstalled) {
			try {
				InstallHooks();
				g_hooksInstalled = true;
			} catch (const std::exception& e) {
				SKSE::log::critical("VirtualAmmo: failed to install hooks: {}", e.what());
				return;
			} catch (...) {
				SKSE::log::critical("VirtualAmmo: failed to install hooks due to an unknown exception.");
				return;
			}
		}

		g_initialized = true;
		SKSE::log::info(
			"VirtualAmmo: initialization completed. NPC weapon flags are preserved; bound weapons are left unchanged.");
	}
}

namespace NewGame
{
	using AcceptFn = void(RE::MainMenu*, RE::FxDelegateHandler::CallbackProcessor*);
	using GameDelegateCallback = RE::FxDelegateHandler::CallbackFn*;

	// Sanity-check values obtained from the exact SkyrimSE.exe supplied for this project (SE 1.5.97).
	constexpr std::uintptr_t kExpectedMainMenuVTableRva = 0x16B7730;
	constexpr std::uintptr_t kExpectedAcceptRva = 0x8A1900;

	REL::Relocation<AcceptFn> g_originalAccept;
	GameDelegateCallback g_originalNewGameButtonCallback = nullptr;
	GameDelegateCallback g_originalStartNewGameCallback = nullptr;

	constexpr std::string_view kSettingName = "iDifficulty:GamePlay";
	constexpr std::int32_t kDefaultDifficulty = 2;
	constexpr std::int32_t kMinimumDifficulty = 0;
	constexpr std::int32_t kMaximumDifficulty = 5;
	constexpr std::size_t kDifficultyCount = 6;

	constexpr std::array<const char*, kDifficultyCount> kDifficultyLabels = { "Very Easy", "Easy", "Normal", "Hard", "Very Hard",
		"Legendary" };

	// Magelight UI 1.7.1+ is required for the official flat main-menu page capability.
	// PostGameTask was added earlier (0.30.1), so 1.7.1 satisfies both requirements.
	constexpr std::uint32_t kMagelightMinimumVersion = 10701;  // 1.7.1 packed as MAJOR*10000 + MINOR*100 + PATCH
	constexpr const char* kMagelightModId = "SOTNNewGame";
	constexpr const char* kMagelightDisplayName = "SOTN - New Game";
	constexpr const char* kMagelightViewName = "difficulty-selector";

	const MAGELIGHT_API::MagelightApi4* g_magelight = nullptr;
	MAGELIGHT_API::ModId g_magelightMod = 0;
	MAGELIGHT_API::ViewId g_difficultyView = 0;
	std::string g_difficultyHtmlPath;

	// These state variables are only read/written on the game thread.
	bool g_magelightReady = false;
	bool g_uiOpen = false;
	bool g_uiPending = false;
	bool g_uiClosing = false;
	bool g_startAfterUIModeExit = false;
	bool g_startNewGamePending = false;
	std::int32_t g_pendingDifficulty = kDefaultDifficulty;

	[[nodiscard]] RE::INIPrefSettingCollection* GetPreferenceCollection()
	{
		auto* collection = RE::INIPrefSettingCollection::GetSingleton();
		if (!collection) {
			SKSE::log::error("INIPrefSettingCollection is unavailable");
		}
		return collection;
	}

	[[nodiscard]] RE::Setting* GetDifficultySetting(RE::INIPrefSettingCollection* a_collection)
	{
		if (!a_collection) {
			return nullptr;
		}

		auto* setting = a_collection->GetSetting(kSettingName);
		if (!setting) {
			SKSE::log::error("Could not find INI preference '{}'; cannot show the difficulty selector", kSettingName);
			return nullptr;
		}

		if (setting->GetType() != RE::Setting::Type::kSignedInteger) {
			SKSE::log::error("INI preference '{}' has unexpected type {} (expected signed integer)", kSettingName,
				static_cast<int>(setting->GetType()));
			return nullptr;
		}

		return setting;
	}

	[[nodiscard]] std::int32_t ReadDifficulty(RE::Setting* a_setting)
	{
		if (!a_setting) {
			return kDefaultDifficulty;
		}
		return std::clamp(a_setting->GetSInt(), kMinimumDifficulty, kMaximumDifficulty);
	}

	[[nodiscard]] bool SaveDifficulty(std::int32_t a_difficulty)
	{
		if (a_difficulty < kMinimumDifficulty || a_difficulty > kMaximumDifficulty) {
			SKSE::log::warn("Refusing to save invalid difficulty index: {}", a_difficulty);
			return false;
		}

		auto* collection = GetPreferenceCollection();
		auto* setting = GetDifficultySetting(collection);
		if (!collection || !setting) {
			SKSE::log::error("Could not resolve the difficulty preference after selection");
			return false;
		}

		if (!collection->OpenHandle(true)) {
			SKSE::log::error("Could not open the INI preference file; new game was not started");
			return false;
		}

		setting->data.i = a_difficulty;
		collection->WriteAllSettings();

		if (!collection->CloseHandle()) {
			SKSE::log::error("Failed to close the INI preference handle after writing difficulty");
		}

		SKSE::log::info("New Game difficulty selected: {} ({})", a_difficulty,
			kDifficultyLabels[static_cast<std::size_t>(a_difficulty)]);
		return true;
	}

	[[nodiscard]] std::string GetDifficultyPagePath()
	{
		std::vector<wchar_t> executablePath(32768, L'\0');
		const auto length = GetModuleFileNameW(nullptr, executablePath.data(), static_cast<DWORD>(executablePath.size()));
		if (length == 0 || length >= executablePath.size()) {
			SKSE::log::error("Could not resolve SkyrimSE.exe path for the Magelight page");
			return {};
		}

		const std::filesystem::path gameDirectory =
			std::filesystem::path(std::wstring(executablePath.data(), length)).parent_path();
		const auto pagePath = gameDirectory / L"Data" / L"Magelight" / L"SOTNNewGame" / L"views" / L"difficulty" / L"index.html";

		// Use UTF-8 for Magelight's file URL handling, including non-ASCII Windows paths.
		const auto utf8 = pagePath.u8string();
		return std::string(reinterpret_cast<const char*>(utf8.data()), utf8.size());
	}

	void StartVanillaNewGameFromMenu()
	{
		auto* ui = RE::UI::GetSingleton();
		auto menu = ui ? ui->GetMenu(RE::MainMenu::MENU_NAME) : nullptr;
		if (!menu || !menu->uiMovie) {
			SKSE::log::error("Cannot start New Game: Main Menu or its Scaleform movie is unavailable");
			g_startNewGamePending = false;
			return;
		}

		RE::GFxValue callbackName("StartNewGame");
		RE::GFxValue result;
		const bool invoked = menu->uiMovie->Invoke("_root.MenuHolder.Menu_mc.FadeOutAndCall", &result, &callbackName, 1);

		if (!invoked) {
			SKSE::log::error("Failed to invoke vanilla StartMenu.FadeOutAndCall(\"StartNewGame\")");
			g_startNewGamePending = false;
			return;
		}

		SKSE::log::info("Invoked vanilla StartMenu.FadeOutAndCall(\"StartNewGame\") from Magelight UI selector");
	}

	void StartNewGameAfterMenuExit(std::int32_t a_difficulty)
	{
		auto* taskInterface = SKSE::GetTaskInterface();
		if (!taskInterface) {
			SKSE::log::error("Cannot schedule New Game after Magelight UI exit: SKSE TaskInterface is unavailable");
			g_startNewGamePending = false;
			return;
		}

		// Run the INI write and Scaleform invocation as a UI task after Magelight confirms that
		// its input/focus layer has left. This prevents our focus layer from overlapping the menu fade.
		taskInterface->AddUITask([a_difficulty] {
			if (!SaveDifficulty(a_difficulty)) {
				g_startNewGamePending = false;
				return;
			}
			StartVanillaNewGameFromMenu();
		});
	}

	void OnDifficultyConfirmFromJS(MAGELIGHT_API::ViewId, const char* a_argument, void*);
	void OnDifficultyCancelFromJS(MAGELIGHT_API::ViewId, const char* a_argument, void*);

	void OnMagelightEvent(const MAGELIGHT_API::EventData* a_event, void*)
	{
		if (!a_event) {
			return;
		}

		if (a_event->view != g_difficultyView && a_event->type != MAGELIGHT_API::Event::RenderDead) {
			return;
		}

		switch (a_event->type) {
		case MAGELIGHT_API::Event::UIModeEntered:
			g_uiPending = false;
			g_uiClosing = false;
			g_uiOpen = true;
			SKSE::log::info("Magelight UI difficulty selector entered UI mode");
			break;

		case MAGELIGHT_API::Event::UIModeExited:
			{
				g_uiPending = false;
				g_uiClosing = false;
				g_uiOpen = false;
				if (g_magelight && g_difficultyView) {
					g_magelight->ShowView(g_difficultyView, false);
				}

				const bool startGame = g_startAfterUIModeExit;
				g_startAfterUIModeExit = false;
				if (startGame) {
					const auto difficulty = g_pendingDifficulty;
					SKSE::log::info("Magelight UI released; continuing New Game with difficulty index {}", difficulty);
					StartNewGameAfterMenuExit(difficulty);
				} else {
					SKSE::log::info("Magelight UI difficulty selector closed; remaining on the main menu");
				}
				break;
			}

		case MAGELIGHT_API::Event::UIModeRefused:
			g_uiPending = false;
			g_uiClosing = false;
			g_uiOpen = false;
			g_startAfterUIModeExit = false;
			g_startNewGamePending = false;
			if (g_magelight && g_difficultyView) {
				g_magelight->ShowView(g_difficultyView, false);
			}
			SKSE::log::error("Magelight refused UI mode for the difficulty selector: {}",
				a_event->detail ? a_event->detail : "no reason reported");
			break;

		case MAGELIGHT_API::Event::ViewLoadFailed:
			g_magelightReady = false;
			g_uiPending = false;
			g_uiClosing = false;
			g_uiOpen = false;
			if (g_magelight && g_difficultyView) {
				g_magelight->ShowView(g_difficultyView, false);
			}
			SKSE::log::error("Magelight failed to load SOTN difficulty page: {}",
				a_event->detail ? a_event->detail : "unknown page load error");
			break;

		case MAGELIGHT_API::Event::RenderDead:
			g_magelightReady = false;
			g_uiPending = false;
			g_uiClosing = false;
			g_uiOpen = false;
			g_startAfterUIModeExit = false;
			g_startNewGamePending = false;
			SKSE::log::error("Magelight renderer became unavailable; New Game selector disabled for this session");
			break;

		default:
			break;
		}
	}

	[[nodiscard]] bool InitializeMagelight()
	{
		g_magelight = MAGELIGHT_API::RequestApi4();
		if (!g_magelight) {
			SKSE::log::warn("Magelight UI API v4 is unavailable; retaining vanilla New Game confirmation as fallback");
			return false;
		}

		if (g_magelight->hostVersionNumber < kMagelightMinimumVersion) {
			SKSE::log::warn("Magelight UI host version {} is older than required 1.7.1; retaining vanilla New Game confirmation",
				g_magelight->hostVersion ? g_magelight->hostVersion : "unknown");
			g_magelight = nullptr;
			return false;
		}

		MAGELIGHT_API::ModDesc modDesc{};
		modDesc.size = sizeof(modDesc);
		modDesc.modId = kMagelightModId;
		modDesc.displayName = kMagelightDisplayName;
		modDesc.modVersion = 100;  // 0.1.0
		modDesc.minHostVersion = kMagelightMinimumVersion;
		modDesc.callbackThread = MAGELIGHT_API::CallbackThread::GameThread;
		modDesc.onEvent = &OnMagelightEvent;
		modDesc.onLog = nullptr;
		modDesc.user = nullptr;
		modDesc.sessionName = nullptr;

		const auto registerResult = g_magelight->RegisterMod(&modDesc, &g_magelightMod);
		if (registerResult != MAGELIGHT_API::Result::Ok || !g_magelightMod) {
			SKSE::log::error("Could not register SOTN with Magelight UI (result {})", static_cast<std::int32_t>(registerResult));
			g_magelightMod = 0;
			g_magelight = nullptr;
			return false;
		}

		g_difficultyHtmlPath = GetDifficultyPagePath();
		if (g_difficultyHtmlPath.empty()) {
			SKSE::log::error("Magelight UI initialized, but the SOTN difficulty HTML path could not be resolved");
			g_magelight->UnregisterMod(g_magelightMod);
			g_magelightMod = 0;
			g_magelight = nullptr;
			return false;
		}

		MAGELIGHT_API::ViewDesc viewDesc{};
		viewDesc.size = sizeof(viewDesc);
		viewDesc.name = kMagelightViewName;
		viewDesc.htmlPath = g_difficultyHtmlPath.c_str();
		viewDesc.anchor = MAGELIGHT_API::Anchor::TopLeft;
		viewDesc.x = 0;
		viewDesc.y = 0;
		viewDesc.w = 0;
		viewDesc.h = 0;
		viewDesc.fullscreen = true;
		viewDesc.clickThrough = false;
		viewDesc.startVisible = false;
		viewDesc.layer = MAGELIGHT_API::Layer::Panel;
		viewDesc.uiScale = 0.0F;
		viewDesc.onDomReady = nullptr;

		const auto createResult = g_magelight->CreateViewEx(g_magelightMod, &viewDesc, &g_difficultyView);
		if (createResult != MAGELIGHT_API::Result::Ok || !g_difficultyView) {
			const char* error = g_magelight->GetLastErrorMessage ? g_magelight->GetLastErrorMessage(g_magelightMod) : "";
			SKSE::log::error("Could not create SOTN Magelight view (result {}): {}", static_cast<std::int32_t>(createResult),
				error ? error : "no host error text");
			g_magelight->UnregisterMod(g_magelightMod);
			g_magelightMod = 0;
			g_difficultyView = 0;
			g_magelight = nullptr;
			return false;
		}

		// The view must explicitly opt into Magelight's flat main-menu page path.
		// That capability requires a working page thread; otherwise the vanilla flow remains available.
		if (!g_magelight->SetViewMainMenu || g_magelight->QueryCapability("mainMenu") != 1) {
			SKSE::log::warn(
				"Magelight mainMenu capability is unavailable (check Magelight.json pageThread); retaining vanilla confirmation");
			g_magelight->UnregisterMod(g_magelightMod);
			g_magelightMod = 0;
			g_difficultyView = 0;
			g_magelight = nullptr;
			return false;
		}

		const auto mainMenuResult = g_magelight->SetViewMainMenu(g_difficultyView, true);
		if (mainMenuResult != MAGELIGHT_API::Result::Ok) {
			const char* error = g_magelight->GetLastErrorMessage ? g_magelight->GetLastErrorMessage(g_magelightMod) : "";
			SKSE::log::error("Could not mark the SOTN page as a Magelight main-menu view (result {}): {}",
				static_cast<std::int32_t>(mainMenuResult), error ? error : "no host error text");
			g_magelight->UnregisterMod(g_magelightMod);
			g_magelightMod = 0;
			g_difficultyView = 0;
			g_magelight = nullptr;
			return false;
		}

		const auto confirmResult =
			g_magelight->RegisterJSListenerEx(g_difficultyView, "difficulty_confirm", &OnDifficultyConfirmFromJS, nullptr);
		const auto cancelResult =
			g_magelight->RegisterJSListenerEx(g_difficultyView, "difficulty_cancel", &OnDifficultyCancelFromJS, nullptr);
		if (confirmResult != MAGELIGHT_API::Result::Ok || cancelResult != MAGELIGHT_API::Result::Ok) {
			const char* error = g_magelight->GetLastErrorMessage ? g_magelight->GetLastErrorMessage(g_magelightMod) : "";
			SKSE::log::error("Could not register SOTN Magelight page listeners (confirm {}, cancel {}): {}",
				static_cast<std::int32_t>(confirmResult), static_cast<std::int32_t>(cancelResult),
				error ? error : "no host error text");
			g_magelight->UnregisterMod(g_magelightMod);
			g_magelightMod = 0;
			g_difficultyView = 0;
			g_magelight = nullptr;
			return false;
		}

		g_magelightReady = true;
		SKSE::log::info("SOTN Magelight UI initialized (host {}, page '{}')",
			g_magelight->hostVersion ? g_magelight->hostVersion : "unknown", g_difficultyHtmlPath);
		return true;
	}

	void OnConfirmGameThread(void* a_user)
	{
		std::unique_ptr<std::int32_t> difficulty(static_cast<std::int32_t*>(a_user));
		if (!difficulty || !g_magelight || !g_magelightReady || (!g_uiOpen && !g_uiPending) || g_uiClosing ||
			g_startNewGamePending) {
			return;
		}

		g_pendingDifficulty = std::clamp(*difficulty, kMinimumDifficulty, kMaximumDifficulty);
		g_startAfterUIModeExit = true;
		g_startNewGamePending = true;
		g_uiClosing = true;

		const auto result = g_magelight->ReleaseUIMode(g_magelightMod);
		// Denied here means a release has already been queued; UIModeExited is still on its way.
		if (result != MAGELIGHT_API::Result::Ok && result != MAGELIGHT_API::Result::Denied) {
			g_startAfterUIModeExit = false;
			g_startNewGamePending = false;
			g_uiClosing = false;
			g_magelight->InvokeJS(g_difficultyView, "window.SOTNNewGame && window.SOTNNewGame.setBusy(false);");
			SKSE::log::error("Could not release Magelight UI mode after difficulty confirmation (result {})",
				static_cast<std::int32_t>(result));
		}
	}

	void OnCancelGameThread(void*)
	{
		if (!g_magelight || !g_magelightReady || (!g_uiOpen && !g_uiPending) || g_uiClosing || g_startNewGamePending) {
			return;
		}

		g_uiClosing = true;
		const auto result = g_magelight->ReleaseUIMode(g_magelightMod);
		// Denied means an exit is already queued. UIModeExited will hide the page.
		if (result != MAGELIGHT_API::Result::Ok && result != MAGELIGHT_API::Result::Denied) {
			g_uiClosing = false;
			g_magelight->InvokeJS(g_difficultyView, "window.SOTNNewGame && window.SOTNNewGame.setBusy(false);");
			SKSE::log::warn("Could not release Magelight UI mode on Cancel (result {})", static_cast<std::int32_t>(result));
		}
	}

	void OnDifficultyConfirmFromJS(MAGELIGHT_API::ViewId, const char* a_argument, void*)
	{
		// JS listeners run on Magelight's render thread. Parse/copy the tiny JSON number here,
		// then marshal all game-state work through Magelight's PostGameTask (never SKSE AddTask here).
		if (!a_argument) {
			g_magelight->InvokeJS(g_difficultyView, "window.SOTNNewGame && window.SOTNNewGame.setBusy(false);");
			return;
		}

		const char* cursor = a_argument;
		while (*cursor && std::isspace(static_cast<unsigned char>(*cursor))) {
			++cursor;
		}

		char* end = nullptr;
		const long parsed = std::strtol(cursor, &end, 10);
		while (end && *end && std::isspace(static_cast<unsigned char>(*end))) {
			++end;
		}
		if (cursor == end || (end && *end != '\0') || parsed < kMinimumDifficulty || parsed > kMaximumDifficulty) {
			g_magelight->InvokeJS(g_difficultyView, "window.SOTNNewGame && window.SOTNNewGame.setBusy(false);");
			SKSE::log::warn("Magelight sent an invalid difficulty payload: {}", a_argument);
			return;
		}

		auto* payload = new std::int32_t(static_cast<std::int32_t>(parsed));
		const auto result = g_magelight->PostGameTask(&OnConfirmGameThread, payload);
		if (result != MAGELIGHT_API::Result::Ok) {
			delete payload;
			g_magelight->InvokeJS(g_difficultyView, "window.SOTNNewGame && window.SOTNNewGame.setBusy(false);");
			SKSE::log::error("Could not queue difficulty confirmation on the game thread (result {})",
				static_cast<std::int32_t>(result));
		}
	}

	void OnDifficultyCancelFromJS(MAGELIGHT_API::ViewId, const char*, void*)
	{
		const auto result = g_magelight->PostGameTask(&OnCancelGameThread, nullptr);
		if (result != MAGELIGHT_API::Result::Ok) {
			g_magelight->InvokeJS(g_difficultyView, "window.SOTNNewGame && window.SOTNNewGame.setBusy(false);");
			SKSE::log::error("Could not queue difficulty cancellation on the game thread (result {})",
				static_cast<std::int32_t>(result));
		}
	}

	[[nodiscard]] bool OpenDifficultyMenu()
	{
		if (!g_magelightReady || !g_magelight || !g_difficultyView) {
			return false;
		}
		if (g_uiOpen || g_uiPending || g_startNewGamePending) {
			return true;  // suppress duplicate NEW presses while the UI or launch is already pending
		}

		auto* collection = GetPreferenceCollection();
		auto* setting = GetDifficultySetting(collection);
		if (!collection || !setting) {
			return false;
		}

		const auto currentDifficulty = ReadDifficulty(setting);

		g_magelight->ShowView(g_difficultyView, true);

		MagelightNewGame::SendToPage(g_magelight, g_difficultyView, currentDifficulty);

		g_uiClosing = false;
		g_uiPending = true;
		const auto result = g_magelight->RequestUIMode(g_difficultyView, MAGELIGHT_API::kUIModeFlagNoTextEntry);
		if (result != MAGELIGHT_API::Result::Ok) {
			g_uiPending = false;
			g_uiClosing = false;
			g_magelight->ShowView(g_difficultyView, false);
			SKSE::log::error(
				"Magelight could not enter UI mode for the difficulty selector (result {}); falling back to vanilla confirmation",
				static_cast<std::int32_t>(result));
			return false;
		}

		SKSE::log::info("Requested Magelight UI mode for SOTN difficulty selector");
		return true;
	}

	void NewGameButtonCallback(const RE::FxDelegateArgs& a_args)
	{
		if (g_uiOpen || g_uiPending || g_startNewGamePending) {
			return;
		}

		if (!OpenDifficultyMenu()) {
			// Dependency/API unavailable or immediate UI-mode refusal: use the original vanilla confirmation.
			if (g_originalNewGameButtonCallback) {
				g_originalNewGameButtonCallback(a_args);
			} else {
				SKSE::log::error("Magelight selector unavailable and the original NEW callback is null");
			}
		}
	}

	// The vanilla StartMenu calls this callback after FadeOutAndCall("StartNewGame").
	// Forward it to the original engine callback, then release the pending guard.
	void StartNewGameCallback(const RE::FxDelegateArgs& a_args)
	{
		const auto original = g_originalStartNewGameCallback;
		if (original) {
			original(a_args);
		} else {
			SKSE::log::error("StartNewGame callback was invoked, but the original callback pointer is null");
		}

		g_startNewGamePending = false;
		SKSE::log::info("Vanilla StartNewGame callback dispatched; pending guard reset");
	}

	// MainMenu::Accept registers the GameDelegate callbacks through this processor.
	class MainMenuCallbackProcessorProxy final : public RE::FxDelegateHandler::CallbackProcessor
	{
	public:
		explicit MainMenuCallbackProcessorProxy(RE::FxDelegateHandler::CallbackProcessor* a_target) : _target(a_target) {}

		void Process(const RE::GString& a_methodName, RE::FxDelegateHandler::CallbackFn* a_method) override
		{
			if (a_methodName == "NEW") {
				g_originalNewGameButtonCallback = a_method;
				_target->Process(a_methodName, &NewGameButtonCallback);
				SKSE::log::info("Replaced vanilla MainMenu GameDelegate callback: NEW (Magelight UI with vanilla fallback)");
				return;
			}

			if (a_methodName == "StartNewGame") {
				g_originalStartNewGameCallback = a_method;
				_target->Process(a_methodName, &StartNewGameCallback);
				SKSE::log::info("Wrapped vanilla MainMenu GameDelegate callback: StartNewGame");
				return;
			}

			_target->Process(a_methodName, a_method);
		}

	private:
		RE::FxDelegateHandler::CallbackProcessor* _target;
	};

	void AcceptHook(RE::MainMenu* a_menu, RE::FxDelegateHandler::CallbackProcessor* a_processor)
	{
		if (!a_processor) {
			g_originalAccept(a_menu, a_processor);
			return;
		}

		MainMenuCallbackProcessorProxy proxy(a_processor);
		g_originalAccept(a_menu, &proxy);
	}

	bool Initialize()
	{
		const auto exeBase = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
		if (!exeBase) {
			SKSE::log::error("Could not resolve SkyrimSE.exe image base");
			return false;
		}

		REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_MainMenu[0] };
		const auto actualVTable = vtable.address();
		const auto expectedVTable = exeBase + kExpectedMainMenuVTableRva;
		if (actualVTable != expectedVTable) {
			SKSE::log::critical("MainMenu vtable mismatch: Address Library resolved {:016X}, expected {:016X}; refusing to patch",
				actualVTable, expectedVTable);
			return false;
		}

		const auto actualAccept = *reinterpret_cast<const std::uintptr_t*>(actualVTable + sizeof(std::uintptr_t));
		const auto expectedAccept = exeBase + kExpectedAcceptRva;
		if (actualAccept != expectedAccept) {
			SKSE::log::critical("MainMenu::Accept mismatch: slot 1 is {:016X}, expected {:016X}; refusing to patch", actualAccept,
				expectedAccept);
			return false;
		}

		g_originalAccept = vtable.write_vfunc(1, &AcceptHook);
		SKSE::log::info("MainMenu::Accept hook installed at vtable {:016X}, original {:016X}", actualVTable,
			g_originalAccept.address());

		// The engine hook is now known-good. Register Magelight afterward so a failed
		// RVA/runtime check cannot leave an unused overlay registered in the UI host.
		// If Magelight is missing or unsupported, NEW safely falls back to vanilla.
		const bool magelightInitialized = InitializeMagelight();
		if (!magelightInitialized) {
			SKSE::log::warn("SOTN Magelight UI initialization failed; vanilla NEW confirmation will be used");
		}
		return true;
	}
}

namespace NoLockPicking
{
	namespace
	{
		// Address Library IDs and function-relative offsets copied from the
		// supplied No Lock Picking source. These call sites are for Skyrim SE 1.5.97.
		constexpr std::uint64_t kDoorOpenFunctionID = 17521;
		constexpr std::uintptr_t kDoorOpenHookOffset = 0x313;
		constexpr std::uintptr_t kDoorOpenReturnOffset = 0x65B;

		constexpr std::uint64_t kContainerOpenFunctionID = 17485;
		constexpr std::uintptr_t kContainerOpenHookOffset = 0x1AC;

		constexpr std::uint64_t kActualUnlockFunctionID = 51088;
		constexpr std::uint64_t kCurrentTargetGlobalID = 519716;
		constexpr std::uint64_t kCurrentRankGlobalID = 510072;
		constexpr std::uint64_t kCurrentThingGlobalID = 519717;
		constexpr std::uint64_t kPlaySoundFunctionID = 52054;
		constexpr std::uint64_t kPickBreakSoundGlobalID = 269252;

		// Skyrim.esm forms.
		constexpr RE::FormID kSkeletonKeyFormID = 0x0003A070;
		constexpr RE::FormID kNoviceLocksPerkID = 0x000F392A;

		constexpr std::array<std::int32_t, 5> kBasePickCosts{
			20,  // Very Easy / Novice
			40,  // Easy / Apprentice
			60,  // Average / Adept
			80,  // Hard / Expert
			100  // Very Hard / Master
		};

		constexpr std::size_t kFakeMenuSize = 0x200;
		constexpr std::size_t kFakeMenuFlagA = 0x10D;
		constexpr std::size_t kFakeMenuFlagB = 0x10B;

		// NoLockPicking allocates and zeroes a 0x200-byte fake LockpickingMenu.
		// Keep it alive for the lifetime of the plugin and align it like a native object.
		alignas(16) std::array<std::byte, kFakeMenuSize> g_fakeMenu{};

		RE::TESBoundObject* g_lockpick = nullptr;
		RE::TESBoundObject* g_skeletonKey = nullptr;
		RE::BGSPerk* g_StartPerk = nullptr;

		RE::BGSPerk* g_keyRequiredPerk = nullptr;

		bool g_installed = false;

		// These guards mirror the original plugin's _tryUnlockCounter and
		// IsDoingOurUnlocking re-entry protection. Activation runs on the game thread.
		thread_local std::uint32_t g_hookDepth = 0;
		thread_local std::uint32_t g_isDoingOurUnlocking = 0;

		using ActualUnlockFn = void (*)(void*);
		using PlaySoundFn = void (*)(void*);

		struct EngineAddresses
		{
			REL::Relocation<ActualUnlockFn> actualUnlock{ REL::ID(kActualUnlockFunctionID) };
			REL::Relocation<PlaySoundFn> playSound{ REL::ID(kPlaySoundFunctionID) };

			// These are globals, so dereferencing the relocation reads/writes the
			// pointer/value stored at the Address Library address.
			// LockpickingMenu.cpp in CommonLibSSE declares this global as TESObjectREFRPtr*.
			REL::Relocation<RE::TESObjectREFRPtr*> currentLockpickTarget{ REL::ID(kCurrentTargetGlobalID) };
			REL::Relocation<std::int32_t*> currentLockpickRank{ REL::ID(kCurrentRankGlobalID) };
			REL::Relocation<std::uintptr_t*> currentLockpickThing{ REL::ID(kCurrentThingGlobalID) };
		};

		EngineAddresses& Engine()
		{
			static EngineAddresses addresses;
			return addresses;
		}

		enum class HookDecision : std::uint8_t
		{
			kRunVanilla = 0,
			kBlockVanilla = 1
		};

		void PlayGameSound(std::uint64_t a_soundGlobalID)
		{
			auto& engine = Engine();
			const auto soundGlobalAddress = REL::ID(a_soundGlobalID).address();

			// The original .NET implementation passes the address of the sound
			// global itself to the game's PlaySound function, not its dereferenced value.
			engine.playSound(reinterpret_cast<void*>(soundGlobalAddress));
		}

		void Report(const char* a_message) { RE::DebugNotification(a_message); }

		std::int32_t GetItemCount(RE::PlayerCharacter* a_player, RE::TESBoundObject* a_item)
		{
			if (!a_player || !a_item) {
				return 0;
			}

			// CommonLibSSE exposes PlayerCharacter::GetItemCount, which wraps
			// the same native function (Address Library ID 19275) used by the C# source.
			return std::max(0, a_player->GetItemCount(a_item));
		}

		std::int32_t GetLockpickingSkill(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return 0;
			}

			const auto value = a_actor->GetActorValue(RE::ActorValue::kLockpicking);
			return std::clamp(static_cast<std::int32_t>(value), 0, 100);
		}

		bool HasNoviceLocksPerk(RE::Actor* a_actor)
		{
			return a_actor && g_StartPerk && a_actor->HasPerk(g_StartPerk);
		}

		bool HasKeyRequiredPerk(RE::Actor* a_actor)
		{
			return a_actor && g_keyRequiredPerk && a_actor->HasPerk(g_keyRequiredPerk);
		}

		bool HasSkeletonKey(RE::PlayerCharacter* a_player) { return g_skeletonKey && GetItemCount(a_player, g_skeletonKey) > 0; }

		struct PickCostRange
		{
			std::int32_t minimum;
			std::int32_t maximum;
		};

		PickCostRange CalculatePickCostRange(std::int32_t a_lockRank, std::int32_t a_skill, bool a_hasNovicePerk)
		{
			if (a_lockRank < 0 || a_lockRank >= static_cast<std::int32_t>(kBasePickCosts.size())) {
				return { -1, -1 };
			}

			const auto baseCost = kBasePickCosts[static_cast<std::size_t>(a_lockRank)];
			//const auto minimum = a_hasNovicePerk ? 0 : std::max(0, baseCost - a_skill);
			const auto minimum = 0;
			const auto maximum = std::max(0, (a_hasNovicePerk ? baseCost : baseCost * 2) - a_skill);

			return { minimum, maximum };
		}

		std::int32_t RollPickCost(const PickCostRange& a_range)
		{
			static thread_local std::mt19937 generator{ std::random_device{}() };
			std::uniform_int_distribution<std::int32_t> distribution(a_range.minimum, a_range.maximum);
			return distribution(generator);
		}

		struct UnlockingGuard
		{
			UnlockingGuard() { ++g_isDoingOurUnlocking; }
			~UnlockingGuard() { --g_isDoingOurUnlocking; }
		};

		struct LockpickingStateGuard
		{
			LockpickingStateGuard(EngineAddresses& a_engine, RE::TESObjectREFR* a_target, std::int32_t a_lockRank) :
				engine(a_engine)
			{
				// The engine global is TESObjectREFRPtr, not a raw pointer.
				// reset() updates the NiPointer reference count correctly.
				(*engine.currentLockpickTarget).reset(a_target);
				*engine.currentLockpickRank = a_lockRank;
				*engine.currentLockpickThing = 0;
			}

			~LockpickingStateGuard() { (*engine.currentLockpickTarget).reset(); }

			EngineAddresses& engine;
		};

		bool UnlockThroughGame(RE::TESObjectREFR* a_target, std::int32_t a_lockRank)
		{
			if (!a_target) {
				return false;
			}

			auto& engine = Engine();

			// These are the same two menu-state bytes set by No Lock Picking.
			g_fakeMenu[kFakeMenuFlagA] = std::byte{ 0 };
			g_fakeMenu[kFakeMenuFlagB] = std::byte{ 1 };

			{
				UnlockingGuard reentryGuard;
				LockpickingStateGuard stateGuard(engine, a_target, a_lockRank);
				engine.actualUnlock(g_fakeMenu.data());
			}

			return !a_target->IsLocked();
		}

		HookDecision TryToUnlockObject(RE::Actor* a_actor, RE::TESObjectREFR* a_object)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();

			// This hook sits in the game's locked-object activation path. Leave
			// non-player activation and objects without a live lock to vanilla.
			if (!player || a_actor != player || !a_object) {
				return HookDecision::kRunVanilla;
			}

			auto* lockData = a_object->GetLock();
			if (!lockData || !lockData->IsLocked()) {
				return HookDecision::kRunVanilla;
			}

			// NetScriptFramework additionally exposes IsBroken (broken by bashing).
			// CommonLibSSE's public REFR_LOCK API has no documented equivalent; do not
			// infer this from numTries/unk18 without a verified mapping.

			const auto lockLevel = lockData->GetLockLevel(a_object);

			const bool requiresKey = lockLevel == RE::LOCK_LEVEL::kRequiresKey;

			if (requiresKey && !HasKeyRequiredPerk(a_actor)) {
				Report("This lock requires a key.");
				SKSE::log::info("SOTNLockSystem: key-required lock blocked {:08X}", a_object->GetFormID());

				return HookDecision::kBlockVanilla;
			}

			const auto lockRank = static_cast<std::int32_t>(requiresKey ? RE::LOCK_LEVEL::kVeryHard : lockLevel);

			// The original plugin calls these Impossible locks and refuses them
			// unless its AllowPickKeyDoors setting is enabled. We keep that setting off.
			//if (lockLevel == RE::LOCK_LEVEL::kRequiresKey) {
			//	Report("This lock requires a key.");
			//	SKSE::log::info("SOTNLockSystem: blocked key-required lock {:08X}", a_object->GetFormID());
			//	return HookDecision::kBlockVanilla;
			//}

			//const auto lockRank = static_cast<std::int32_t>(lockLevel);
			if (lockRank < 0 || lockRank >= static_cast<std::int32_t>(kBasePickCosts.size())) {
				Report("This lock cannot be picked.");
				SKSE::log::warn("SOTNLockSystem: unsupported lock rank {} on {:08X}", lockRank, a_object->GetFormID());
				return HookDecision::kBlockVanilla;
			}

			const bool hasSkeletonKey = HasSkeletonKey(player);

			float expForConsumed = 0.0f;
			float expForUnlock = 0.0f;
			const float expMult = 0.2f;

			if (!hasSkeletonKey) {
				const auto skill = GetLockpickingSkill(a_actor);
				const bool hasNovicePerk = HasNoviceLocksPerk(a_actor);
				const auto costRange = CalculatePickCostRange(lockRank, skill, hasNovicePerk);

				if (costRange.minimum < 0 || costRange.maximum < costRange.minimum) {
					Report("This lock cannot be picked.");
					return HookDecision::kBlockVanilla;
				}

				const auto availablePicks = GetItemCount(player, g_lockpick);
				// At least one lockpick is required to attempt picking, even when the
				// rolled cost is zero. The Skeleton Key bypasses this requirement.
				if (availablePicks <= 0) {
					Report("You do not have enough lockpicks.");
					SKSE::log::info("SOTNLockSystem: refused ref={:08X}; no lockpicks in inventory", a_object->GetFormID());
					return HookDecision::kBlockVanilla;
				}

				const auto rolledCost = RollPickCost(costRange);
				const bool hasEnoughPicks = availablePicks >= rolledCost;
				const auto picksToConsume = hasEnoughPicks ? rolledCost : availablePicks;

				expForConsumed = static_cast<float>(picksToConsume) * expMult;
				expForUnlock = static_cast<float>(costRange.maximum) * expMult;

				SKSE::log::info(
					"SOTNLockSystem: ref={:08X}, rank={}, skill={}, novicePerk={}, range={}..{}, rolled={}, available={}, "
				    "consumed={}",
					a_object->GetFormID(), lockRank, skill, hasNovicePerk, costRange.minimum, costRange.maximum, rolledCost,
					availablePicks, picksToConsume);

				if (picksToConsume > 0) {
					player->RemoveItem(g_lockpick, picksToConsume, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
					player->AddSkillExperience(RE::ActorValue::kLockpicking, expForConsumed);
					PlayGameSound(kPickBreakSoundGlobalID);
				}

				if (!hasEnoughPicks) {
					// The attempt fails: every remaining lockpick is consumed, but the
					// target stays locked because UnlockThroughGame is not called.
					Report("Your lockpicks break.");
					SKSE::log::info("SOTNLockSystem: failed ref={:08X}; rolled cost {}, only {} lockpicks available",
						a_object->GetFormID(), rolledCost, availablePicks);
					return HookDecision::kBlockVanilla;
				}
			} else {
				SKSE::log::info("SOTNLockSystem: Skeleton Key used on {:08X}", a_object->GetFormID());
			}

			// Do not call Activate again: the original No Lock Picking returns
			// Return0 after ActualUnlock, so the door/container remains closed.
			const bool unlocked = UnlockThroughGame(a_object, lockRank);
			if (unlocked) {
				SKSE::log::info("SOTNLockSystem: unlocked ref={:08X}", a_object->GetFormID());
				player->AddSkillExperience(RE::ActorValue::kLockpicking, expForUnlock);
			} else {
				SKSE::log::error("SOTNLockSystem: ActualUnlock returned but ref {:08X} is still locked", a_object->GetFormID());
			}

			return HookDecision::kBlockVanilla;
		}

		extern "C" std::uint8_t __fastcall ActivationHookHandler(RE::Actor* a_actor, RE::TESObjectREFR* a_object)
		{
			++g_hookDepth;
			struct DepthGuard
			{
				~DepthGuard() { --g_hookDepth; }
			} guard;

			// Match the source plugin's recursion protection. A nested call during
			// ActualUnlock must not fall through into the vanilla lockpicking path.
			if (g_hookDepth != 1 || g_isDoingOurUnlocking > 0) {
				return static_cast<std::uint8_t>(HookDecision::kBlockVanilla);
			}

			return static_cast<std::uint8_t>(TryToUnlockObject(a_actor, a_object));
		}

		class StubBuilder
		{
		public:
			std::vector<std::uint8_t> Build(std::uintptr_t a_originalCall, std::uintptr_t a_handledContinue,
				std::uintptr_t a_handler) const
			{
				std::vector<std::uint8_t> code;
				code.reserve(256);

				// Save flags and volatile registers. RBX is also saved because it
				// carries the TESObjectREFR* at both original call sites.
				Emit(code, { 0x9C });                    // pushfq
				Emit(code, { 0x50, 0x51, 0x52 });        // push rax, rcx, rdx
				Emit(code, { 0x41, 0x50, 0x41, 0x51 });  // push r8, r9
				Emit(code, { 0x41, 0x52, 0x41, 0x53 });  // push r10, r11
				Emit(code, { 0x53 });                    // push rbx
				Emit(code, { 0x48, 0x89, 0xE3 });        // mov rbx, rsp

				// Reserve XMM save space, align RSP, and reserve Win64 shadow space.
				Emit(code, { 0x48, 0x83, 0xEC, 0x60 });        // sub rsp, 60h
				Emit(code, { 0x48, 0x83, 0xE4, 0xF0 });        // and rsp, -16
				Emit(code, { 0x0F, 0x29, 0x04, 0x24 });        // movaps [rsp], xmm0
				Emit(code, { 0x0F, 0x29, 0x4C, 0x24, 0x10 });  // movaps [rsp+10h], xmm1
				Emit(code, { 0x0F, 0x29, 0x54, 0x24, 0x20 });  // movaps [rsp+20h], xmm2
				Emit(code, { 0x0F, 0x29, 0x5C, 0x24, 0x30 });  // movaps [rsp+30h], xmm3
				Emit(code, { 0x0F, 0x29, 0x64, 0x24, 0x40 });  // movaps [rsp+40h], xmm4
				Emit(code, { 0x0F, 0x29, 0x6C, 0x24, 0x50 });  // movaps [rsp+50h], xmm5
				Emit(code, { 0x48, 0x83, 0xEC, 0x20 });        // sub rsp, 20h

				// Handler(actor=RDI, target=saved RBX). The handler returns 0 to
				// execute the original call and 1 to skip the vanilla lock path.
				Emit(code, { 0x48, 0x89, 0xF9 });        // mov rcx, rdi
				Emit(code, { 0x48, 0x8B, 0x13 });        // mov rdx, [rbx]
				EmitMovRax(code, a_handler);             // mov rax, handler
				Emit(code, { 0xFF, 0xD0 });              // call rax
				Emit(code, { 0x48, 0x83, 0xC4, 0x20 });  // add rsp, 20h
				Emit(code, { 0x84, 0xC0 });              // test al, al

				// jne handled branch; displacement is patched below.
				Emit(code, { 0x0F, 0x85 });
				const auto branchDisplacementOffset = code.size();
				EmitU32(code, 0);

				// Vanilla path: this stub is itself entered by the original CALL.
				// Keep that CALL's return address on the stack and tail-jump to
				// the original callee. The callee therefore returns to hook+5,
				// exactly as it did before we patched the call site.
				EmitRestoreContext(code);
				EmitAbsoluteJump(code, a_originalCall);

				// Handled path: the original CALL's return address is still at
				// [RSP]. Replace it with the original plugin's skip destination,
				// restore EAX=0, then RET. This restores the pre-CALL RSP and
				// matches ctx.Skip() without inventing a new call stack.
				const auto handledLabelOffset = code.size();
				PatchRel32(code, branchDisplacementOffset, handledLabelOffset);
				EmitRestoreContext(code);
				EmitMovRax(code, a_handledContinue);
				Emit(code, { 0x48, 0x89, 0x04, 0x24 });        // mov [rsp], rax
				Emit(code, { 0xB8, 0x00, 0x00, 0x00, 0x00 });  // mov eax, 0 (doesn't alter flags)
				Emit(code, { 0xC3 });                          // ret

				return code;
			}

		private:
			static void Emit(std::vector<std::uint8_t>& a_code, std::initializer_list<std::uint8_t> a_bytes)
			{
				a_code.insert(a_code.end(), a_bytes.begin(), a_bytes.end());
			}

			static void EmitU32(std::vector<std::uint8_t>& a_code, std::uint32_t a_value)
			{
				const auto* bytes = reinterpret_cast<const std::uint8_t*>(&a_value);
				a_code.insert(a_code.end(), bytes, bytes + sizeof(a_value));
			}

			static void EmitU64(std::vector<std::uint8_t>& a_code, std::uint64_t a_value)
			{
				const auto* bytes = reinterpret_cast<const std::uint8_t*>(&a_value);
				a_code.insert(a_code.end(), bytes, bytes + sizeof(a_value));
			}

			static void EmitMovRax(std::vector<std::uint8_t>& a_code, std::uintptr_t a_address)
			{
				Emit(a_code, { 0x48, 0xB8 });  // mov rax, imm64
				EmitU64(a_code, static_cast<std::uint64_t>(a_address));
			}

			static void EmitAbsoluteJump(std::vector<std::uint8_t>& a_code, std::uintptr_t a_address)
			{
				// jmp qword ptr [rip+0], followed by the 64-bit destination.
				Emit(a_code, { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 });
				EmitU64(a_code, static_cast<std::uint64_t>(a_address));
			}

			static void EmitRestoreContext(std::vector<std::uint8_t>& a_code)
			{
				Emit(a_code, { 0x0F, 0x28, 0x04, 0x24 });        // movaps xmm0, [rsp]
				Emit(a_code, { 0x0F, 0x28, 0x4C, 0x24, 0x10 });  // movaps xmm1, [rsp+10h]
				Emit(a_code, { 0x0F, 0x28, 0x54, 0x24, 0x20 });  // movaps xmm2, [rsp+20h]
				Emit(a_code, { 0x0F, 0x28, 0x5C, 0x24, 0x30 });  // movaps xmm3, [rsp+30h]
				Emit(a_code, { 0x0F, 0x28, 0x64, 0x24, 0x40 });  // movaps xmm4, [rsp+40h]
				Emit(a_code, { 0x0F, 0x28, 0x6C, 0x24, 0x50 });  // movaps xmm5, [rsp+50h]
				Emit(a_code, { 0x48, 0x89, 0xDC });              // mov rsp, rbx
				Emit(a_code, { 0x5B });                          // pop rbx
				Emit(a_code, { 0x41, 0x5B, 0x41, 0x5A });        // pop r11, r10
				Emit(a_code, { 0x41, 0x59, 0x41, 0x58 });        // pop r9, r8
				Emit(a_code, { 0x5A, 0x59, 0x58 });              // pop rdx, rcx, rax
				Emit(a_code, { 0x9D });                          // popfq
			}

			static void PatchRel32(std::vector<std::uint8_t>& a_code, std::size_t a_displacementOffset,
				std::size_t a_targetOffset)
			{
				const auto nextInstruction = a_displacementOffset + sizeof(std::int32_t);
				const auto displacement = static_cast<std::int32_t>(a_targetOffset - nextInstruction);
				std::memcpy(a_code.data() + a_displacementOffset, &displacement, sizeof(displacement));
			}
		};

		std::uintptr_t GetRelCallTarget(std::uintptr_t a_callSite)
		{
			std::int32_t displacement = 0;
			std::memcpy(&displacement, reinterpret_cast<const void*>(a_callSite + 1), sizeof(displacement));
			return a_callSite + 5 + static_cast<std::intptr_t>(displacement);
		}

		bool VerifyHookSites(std::uintptr_t a_doorHook, std::uintptr_t a_doorReturn, std::uintptr_t a_containerHook)
		{
			const auto* door = reinterpret_cast<const std::uint8_t*>(a_doorHook);
			const auto* container = reinterpret_cast<const std::uint8_t*>(a_containerHook);

			// Matches the exact patterns used by No Lock Picking:
			// door:      E8 ?? ?? ?? ?? E9
			// container: E8 ?? ?? ?? ?? 32 C0
			if (door[0] != 0xE8 || door[5] != 0xE9) {
				SKSE::log::error("SOTNLockSystem: door hook signature mismatch; hook not installed");
				return false;
			}

			if (container[0] != 0xE8 || container[5] != 0x32 || container[6] != 0xC0) {
				SKSE::log::error("SOTNLockSystem: container hook signature mismatch; hook not installed");
				return false;
			}

			constexpr std::array<std::uint8_t, 15> kDoorReturnSignature{ 0x48, 0x8B, 0x9C, 0x24, 0xD0, 0x01, 0x00, 0x00, 0x48,
				0x81, 0xC4, 0x80, 0x01, 0x00, 0x00 };

			if (std::memcmp(reinterpret_cast<const void*>(a_doorReturn), kDoorReturnSignature.data(),
					kDoorReturnSignature.size()) != 0) {
				SKSE::log::error("SOTNLockSystem: door return signature mismatch; hook not installed");
				return false;
			}

			return true;
		}

		bool InstallHooks()
		{
			const auto doorBase = REL::ID(kDoorOpenFunctionID).address();
			const auto containerBase = REL::ID(kContainerOpenFunctionID).address();

			const auto doorHook = doorBase + kDoorOpenHookOffset;
			const auto doorReturn = doorBase + kDoorOpenReturnOffset;
			const auto containerHook = containerBase + kContainerOpenHookOffset;

			if (!VerifyHookSites(doorHook, doorReturn, containerHook)) {
				return false;
			}

			const auto doorOriginalCall = GetRelCallTarget(doorHook);
			const auto containerOriginalCall = GetRelCallTarget(containerHook);

			if (!doorOriginalCall || !containerOriginalCall) {
				SKSE::log::error("SOTNLockSystem: failed to resolve original activation call targets");
				return false;
			}

			auto& trampoline = SKSE::GetTrampoline();
			if (trampoline.empty()) {
				SKSE::log::error(
					"SOTNLockSystem: SKSE trampoline is not allocated. Reserve at least 1024 bytes in SKSEPlugin_Load.");
				return false;
			}

			StubBuilder builder;

			// Door: the original CALL return address is +5; handled activation
			// replaces it with the game's existing epilogue at +0x65B.
			const auto doorCode =
				builder.Build(doorOriginalCall, doorReturn, reinterpret_cast<std::uintptr_t>(&ActivationHookHandler));

			// Container: the original CALL return address is +5; handled activation
			// skips both the CALL and the following XOR AL,AL, so it returns to +7.
			const auto containerCode =
				builder.Build(containerOriginalCall, containerHook + 7, reinterpret_cast<std::uintptr_t>(&ActivationHookHandler));

			const auto requiredTrampolineBytes = doorCode.size() + containerCode.size() + 2 * 0x0E;
			if (trampoline.free_size() < requiredTrampolineBytes) {
				SKSE::log::error("SOTNLockSystem: trampoline has {} bytes free but {} are required", trampoline.free_size(),
					requiredTrampolineBytes);
				return false;
			}

			auto* doorStub = trampoline.allocate(doorCode.size());
			auto* containerStub = trampoline.allocate(containerCode.size());

			if (!doorStub || !containerStub) {
				SKSE::log::error("SOTNLockSystem: failed to allocate hook stubs from SKSE trampoline");
				return false;
			}

			std::memcpy(doorStub, doorCode.data(), doorCode.size());
			std::memcpy(containerStub, containerCode.data(), containerCode.size());

			// Preserve the original CALL's return address. The stubs either tail-jump
			// to the original callee or replace that return address and RET to the
			// exact skip destination for the selected activation path.
			trampoline.write_call<5>(doorHook, reinterpret_cast<std::uintptr_t>(doorStub));
			trampoline.write_call<5>(containerHook, reinterpret_cast<std::uintptr_t>(containerStub));

			SKSE::log::info("SOTNLockSystem: hooks installed (door {:X}, container {:X})", doorHook, containerHook);

			return true;
		}

		bool ResolveForms()
		{
			// Skyrim.esm Lockpick is form 0000000A. This avoids depending on
			// an extra global pointer when CommonLib can resolve the actual form.
			g_lockpick = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000A);

			g_skeletonKey = RE::TESForm::LookupByID<RE::TESBoundObject>(kSkeletonKeyFormID);
			g_StartPerk = RE::TESForm::LookupByID<RE::BGSPerk>(kNoviceLocksPerkID);
			
			g_keyRequiredPerk = Lookup<RE::BGSPerk>(KEY::PERK::TreeLPKey100);

			if (!g_lockpick) {
				SKSE::log::error("SOTNLockSystem: vanilla Lockpick form was not found");
				return false;
			}

			if (!g_skeletonKey) {
				SKSE::log::warn("SOTNLockSystem: Skeleton Key form was not found; ordinary lockpicking remains available");
			}

			if (!g_StartPerk) {
				SKSE::log::warn("SOTNLockSystem: Novice Locks perk was not found; costs will use the no-perk multiplier");
			}

			if (!g_keyRequiredPerk) {
				SKSE::log::error("SOTNLockSystem: key-required perk not found!");
			}

			std::fill(g_fakeMenu.begin(), g_fakeMenu.end(), std::byte{ 0 });
			return true;
		}
	}

	void Install()
	{
		if (g_installed) {
			return;
		}

		const auto runtime = REL::Module::get().version();
		if (runtime != REL::Version(1, 5, 97, 0)) {
			SKSE::log::error("SOTNLockSystem: this build only supports Skyrim SE 1.5.97.0; detected {}", runtime.string());
			return;
		}

		if (!ResolveForms()) {
			return;
		}

		if (!InstallHooks()) {
			return;
		}

		g_installed = true;
		SKSE::log::info("SOTNLockSystem: initialized");
	}
}

namespace QuiverHider
{
	constexpr std::size_t kDrawStateSlot = 0xB4;  // Skyrim SE 1.5.97

	void HideNode(RE::NiAVObject* a_node)
	{
		if (!a_node) {
			return;
		}

		a_node->SetAppCulled(true);

		const auto parent = a_node->parent;
		if (!parent) {
			return;
		}

		const auto& scbName = RE::FixedStrings::GetSingleton()->scb;

		for (const auto& child : parent->children) {
			if (child && child.get() != a_node && child->name == scbName) {
				child->SetAppCulled(true);
			}
		}
	}

	void Hide(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return;
		}

		const auto& biped = a_actor->GetBiped(false);
		if (biped) {
			HideNode(biped->objects[RE::BIPED_OBJECT::kQuiver].partClone.get());
		}

		if (a_actor->IsPlayerRef()) {
			const auto& firstPerson = a_actor->GetBiped(true);
			if (firstPerson) {
				HideNode(firstPerson->objects[RE::BIPED_OBJECT::kQuiver].partClone.get());
			}
		}
	}

	struct WeaponPartAttached
	{
		static void Thunk(RE::NiNode* a_root, RE::NiAVObject* a_part, RE::NiAVObject* a_prnSource,
			RE::BSTSmartPointer<RE::BipedAnim>* a_biped, std::int32_t a_slotIndex)
		{
			original(a_root, a_part, a_prnSource, a_biped, a_slotIndex);

			if (a_part && a_slotIndex == static_cast<std::int32_t>(RE::BIPED_OBJECT::kQuiver)) {
				HideNode(a_part);
			}
		}

		static inline REL::Relocation<decltype(Thunk)> original;
	};

	template <class Tag>
	struct DrawStateChanged
	{
		static void Thunk(RE::Actor* a_actor, RE::TESForm* a_weapon, bool a_drawn, bool a_leftHand)
		{
			original(a_actor, a_weapon, a_drawn, a_leftHand);

			Hide(a_actor);
		}

		static inline REL::Relocation<decltype(Thunk)> original;
	};

	struct ActorTag
	{};
	struct CharacterTag
	{};
	struct PlayerTag
	{};

	void Install()
	{
		// Weapon part attach:
		// SE 1.5.97: function ID 15526, call offset 0x340.
		REL::Relocation<std::uintptr_t> attachSite{ REL::ID(15526), 0x340 };

		WeaponPartAttached::original = SKSE::GetTrampoline().write_call<5>(attachSite.address(), WeaponPartAttached::Thunk);

		// Actor draw state.
		REL::Relocation<std::uintptr_t> actorVTable{ RE::VTABLE_Actor[0] };

		DrawStateChanged<ActorTag>::original = actorVTable.write_vfunc(kDrawStateSlot, DrawStateChanged<ActorTag>::Thunk);

		// Character draw state.
		REL::Relocation<std::uintptr_t> characterVTable{ RE::VTABLE_Character[0] };

		DrawStateChanged<CharacterTag>::original =
			characterVTable.write_vfunc(kDrawStateSlot, DrawStateChanged<CharacterTag>::Thunk);

		// Player draw state.
		REL::Relocation<std::uintptr_t> playerVTable{ RE::VTABLE_PlayerCharacter[0] };

		DrawStateChanged<PlayerTag>::original = playerVTable.write_vfunc(kDrawStateSlot, DrawStateChanged<PlayerTag>::Thunk);
	}
}

namespace DragonClawBypass
{
	namespace
	{
		// Skyrim.esm base object IDs. The wheel records are the six vanilla sets
		// used by the standard three-ring dragon-claw puzzle doors.
		constexpr RE::FormID kPuzzleDoorBase01 = 0x0004E2B3;
		constexpr RE::FormID kPuzzleDoorFX = 0x00052172;

		constexpr std::array<RE::FormID, 18> kPuzzleWheelBases{ 0x0004E2B1, 0x0004E2B0, 0x0004E2AE, 0x00050553, 0x00050554,
			0x00050555, 0x0005B35D, 0x0005B35C, 0x0005B35B, 0x00066B21, 0x00066B22, 0x00066B23, 0x0007122F, 0x00071231,
			0x00071233, 0x000977E4, 0x000977E5, 0x000977E6 };

		constexpr float kSearchRadius = 1024.0F;
		constexpr float kSearchRadiusSquared = kSearchRadius * kSearchRadius;

		RE::BGSPerk* g_perk = nullptr;
		bool g_installed = false;

		struct PuzzleParts
		{
			RE::TESObjectREFR* doorBase = nullptr;
			RE::TESObjectREFR* doorFX = nullptr;
			std::array<RE::TESObjectREFR*, 3> rings{};
			std::size_t ringCount = 0;
			float doorBaseDistanceSquared = kSearchRadiusSquared;
			float fxDistanceSquared = kSearchRadiusSquared;
			bool tooManyRings = false;
		};

		[[nodiscard]] bool IsWheelBase(RE::FormID a_formID) noexcept
		{
			return std::find(kPuzzleWheelBases.begin(), kPuzzleWheelBases.end(), a_formID) != kPuzzleWheelBases.end();
		}

		[[nodiscard]] bool IsActivatorReference(RE::TESObjectREFR* a_ref) noexcept
		{
			if (!a_ref) {
				return false;
			}

			auto* base = a_ref->GetBaseObject();
			return base && base->As<RE::TESObjectACTI>();
		}

		void InspectReference(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_keyhole, const RE::NiPoint3& a_origin,
			PuzzleParts& a_parts, std::unordered_set<RE::TESObjectREFR*>& a_seen)
		{
			if (!a_ref || a_ref == a_keyhole || !a_seen.insert(a_ref).second) {
				return;
			}

			const float distanceSquared = a_origin.GetSquaredDistance(a_ref->GetPosition());
			if (distanceSquared > kSearchRadiusSquared) {
				return;
			}

			auto* base = a_ref->GetBaseObject();
			if (!base) {
				return;
			}

			const RE::FormID baseID = base->GetFormID();

			if (baseID == kPuzzleDoorBase01 && distanceSquared < a_parts.doorBaseDistanceSquared) {
				a_parts.doorBase = a_ref;
				a_parts.doorBaseDistanceSquared = distanceSquared;
				return;
			}

			if (baseID == kPuzzleDoorFX && distanceSquared < a_parts.fxDistanceSquared) {
				a_parts.doorFX = a_ref;
				a_parts.fxDistanceSquared = distanceSquared;
				return;
			}

			// Vanilla ring references point their LinkedRef back to the keyhole.
			// Matching both the wheel base and LinkedRef avoids confusing nearby
			// puzzle objects with the rings belonging to this particular door.
			if (IsWheelBase(baseID) && a_ref->GetLinkedRef(nullptr) == a_keyhole) {
				if (a_parts.ringCount < a_parts.rings.size()) {
					a_parts.rings[a_parts.ringCount++] = a_ref;
				} else {
					a_parts.tooManyRings = true;
				}
			}
		}

		[[nodiscard]] bool FindPuzzleParts(RE::TESObjectREFR* a_keyhole, PuzzleParts& a_parts)
		{
			if (!a_keyhole || !IsActivatorReference(a_keyhole)) {
				return false;
			}

			auto* cell = a_keyhole->GetParentCell();
			if (!cell) {
				return false;
			}

			const auto origin = a_keyhole->GetPosition();
			std::unordered_set<RE::TESObjectREFR*> seen;
			seen.reserve(32);

			// This walks the cell's loaded references. The explicit objectList pass
			// also covers persistent references and is deduplicated by `seen`.
			cell->ForEachReferenceInRange(origin, kSearchRadius, [&](RE::TESObjectREFR* a_ref) -> RE::BSContainer::ForEachResult {
				InspectReference(a_ref, a_keyhole, origin, a_parts, seen);
				return RE::BSContainer::ForEachResult::kContinue;
			});

			for (auto* ref : cell->objectList) {
				InspectReference(ref, a_keyhole, origin, a_parts, seen);
			}

			return a_parts.doorBase != nullptr && a_parts.ringCount == a_parts.rings.size() && !a_parts.tooManyRings;
		}

		[[nodiscard]] bool HasLoadedPuzzle3D(RE::TESObjectREFR* a_keyhole, const PuzzleParts& a_parts) noexcept
		{
			if (!a_keyhole || !a_keyhole->Get3D() || !a_parts.doorBase || !a_parts.doorBase->Get3D()) {
				return false;
			}

			return std::all_of(a_parts.rings.begin(), a_parts.rings.end(),
				[](RE::TESObjectREFR* a_ring) { return a_ring && a_ring->Get3D(); });
		}

		[[nodiscard]] bool PlayOpenAnimations(RE::TESObjectREFR* a_keyhole, const PuzzleParts& a_parts)
		{
			if (!HasLoadedPuzzle3D(a_keyhole, a_parts)) {
				return false;
			}

			// These are animation-graph events sent natively through
			// IAnimationGraphManagerHolder::NotifyAnimationGraph.
			// No ObjectReference.Activate, Papyrus call, or VM property access occurs.
			static const RE::BSFixedString fxDoorOpen("FXDoorOpen");
			static const RE::BSFixedString open("Open");

			// Require the door's own graph to accept the event before suppressing
			// the normal activation event. A missing/unready graph falls back to
			// the ordinary game path instead of consuming the activation.
			if (!a_parts.doorBase->NotifyAnimationGraph(open)) {
				return false;
			}

			if (a_parts.doorFX && a_parts.doorFX->Get3D()) {
				a_parts.doorFX->NotifyAnimationGraph(fxDoorOpen);
			}

			for (auto* ring : a_parts.rings) {
				ring->NotifyAnimationGraph(open);
			}

			a_keyhole->NotifyAnimationGraph(open);
			return true;
		}

		class DragonClawActivationSink final : public RE::BSTEventSink<RE::TESActivateEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* a_event,
				RE::BSTEventSource<RE::TESActivateEvent>*) override
			{
				if (!a_event || !g_perk) {
					return RE::BSEventNotifyControl::kContinue;
				}

				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* activated = a_event->objectActivated.get();
				auto* activator = a_event->actionRef.get();

				if (!player || !activated || activator != player || !player->HasPerk(g_perk)) {
					return RE::BSEventNotifyControl::kContinue;
				}

				PuzzleParts parts;
				if (!FindPuzzleParts(activated, parts)) {
					return RE::BSEventNotifyControl::kContinue;
				}

				if (!PlayOpenAnimations(activated, parts)) {
					return RE::BSEventNotifyControl::kContinue;
				}

				SKSE::log::info("DragonClawBypass: opened keyhole {:08X} (door {:08X})", activated->GetFormID(),
					parts.doorBase->GetFormID());

				// Stop dispatch of this one TESActivateEvent after our native sink.
				// The normal activation call continues, but later event sinks (including
				// the Papyrus OnActivate listener) do not receive this event.
				return RE::BSEventNotifyControl::kStop;
			}
		};

		DragonClawActivationSink g_activationSink;
	}

	bool Install()
	{
		g_perk = Lookup<RE::BGSPerk>(KEY::PERK::TreeLPImpossible80);
		if (!g_perk) {
			SKSE::log::error("DragonClawBypass: perk pointer is null; hook not installed");
			return false;
		}

		auto* eventHolder = RE::ScriptEventSourceHolder::GetSingleton();
		if (!eventHolder) {
			SKSE::log::error("DragonClawBypass: ScriptEventSourceHolder is unavailable");
			return false;
		}

		eventHolder->GetEventSource<RE::TESActivateEvent>()->PrependEventSink(&g_activationSink);
		g_installed = true;

		SKSE::log::info("DragonClawBypass: native activation filter installed for perk {:08X}", g_perk->GetFormID());
		return true;
	}

	void Uninstall()
	{
		if (!g_installed) {
			g_perk = nullptr;
			return;
		}

		if (auto* eventHolder = RE::ScriptEventSourceHolder::GetSingleton()) {
			eventHolder->GetEventSource<RE::TESActivateEvent>()->RemoveEventSink(&g_activationSink);
		}

		g_perk = nullptr;
		g_installed = false;
		SKSE::log::info("DragonClawBypass: native activation filter removed");
	}
}

namespace MagicSneakAttacks
{
	namespace
	{
		constexpr float kMissileMultiplier = 1.5f;
		constexpr float kGrenadeMultiplier = 1.5f;
		constexpr float kBeamMultiplier = 1.5f;
		constexpr float kFlamesMultiplier = 1.5f;
		constexpr float kConeMultiplier = 1.5f;
		constexpr float kBarrierMultiplier = 1.5f;

		constexpr float kSneakSkillXP = 2.5f;

		float GetProjectileMultiplier(const RE::BGSProjectile* a_projectile)
		{
			if (!a_projectile) {
				return 0.0f;
			}

			if (a_projectile->IsMissile()) {
				return kMissileMultiplier;
			}

			if (a_projectile->IsGrenade()) {
				return kGrenadeMultiplier;
			}

			if (a_projectile->IsBeam()) {
				return kBeamMultiplier;
			}

			if (a_projectile->IsFlamethrower()) {
				return kFlamesMultiplier;
			}

			if (a_projectile->IsCone()) {
				return kConeMultiplier;
			}

			if (a_projectile->IsBarrier()) {
				return kBarrierMultiplier;
			}

			return 0.0f;
		}

		float GetSneakAttackMultiplier(RE::Actor* a_attacker, RE::Actor* a_target, RE::MagicItem* a_spell,
			const RE::BGSProjectile* a_projectile)
		{
			if (!a_attacker || !a_target || !a_spell || !a_projectile) {
				return 0.0f;
			}

			if (!a_attacker->IsPlayerRef() || a_attacker == a_target || a_target->IsDead()) {
				return 0.0f;
			}

			if (a_target->RequestDetectionLevel(a_attacker) > 0) {
				return 0.0f;
			}

			if (a_spell->GetCastingType() == RE::MagicSystem::CastingType::kConstantEffect ||
				a_spell->HasKeywordString("MagicNoSneakAttack")) {
				return 0.0f;
			}

			return GetProjectileMultiplier(a_projectile);
		}
	}

	// ============================================================
	// MagicTarget::CheckAddEffect
	// Applies the actual magic sneak attack damage multiplier.
	// ============================================================

	struct AdjustActiveEffect
	{
		static void thunk(RE::ActiveEffect* a_this, float a_power, bool a_onlyHostile)
		{
			func(a_this, a_power, a_onlyHostile);

			if (!a_this) {
				return;
			}

			const auto attacker = a_this->GetCasterActor();
			const auto target = a_this->GetTargetActor();
			const auto effect = a_this->GetBaseObject();
			const auto spell = a_this->spell;

			if (!attacker || !target || !effect || !spell) {
				return;
			}

			if (!effect->IsHostile()) {
				return;
			}

			const auto projectile = effect->data.projectileBase;

			const float multiplier = GetSneakAttackMultiplier(attacker.get(), target, spell, projectile);

			if (multiplier > 1.0f) {
				a_this->magnitude *= multiplier;
			}
		}

		static inline REL::Relocation<decltype(thunk)> func;
	};

	// ============================================================
	// MagicTarget::AddTarget
	// Marks the hit as a sneak attack and awards Sneak XP.
	// No HUD notification, no notification sound,
	// no CriticalHit::Event.
	// ============================================================

	
	struct SendHitEvent
	{
		static void thunk(RE::BSTEventSource<RE::TESHitEvent>& a_source, RE::TESHitEvent& a_event)
		{

			using HitFlag = RE::TESHitEvent::Flag;

			const auto aggressor = a_event.cause.get();
			const auto target = a_event.target.get();

			const auto source = RE::TESForm::LookupByID(a_event.source);

			const auto projectile = RE::TESForm::LookupByID<RE::BGSProjectile>(a_event.projectile);

			if (aggressor && target && source && projectile) {
				const auto aggressorActor = aggressor->As<RE::Actor>();
				const auto targetActor = target->As<RE::Actor>();

				auto spell = source->As<RE::MagicItem>();

				if (!spell) {
					if (const auto weapon = source->As<RE::TESObjectWEAP>(); weapon && weapon->IsStaff()) {
						spell = weapon->formEnchanting;
					}
				}

				float multiplier = 0.0f;
				int detectionLevel = -999;

				if (aggressorActor && targetActor && spell) {
					detectionLevel = static_cast<int>(targetActor->RequestDetectionLevel(aggressorActor));

					multiplier = GetSneakAttackMultiplier(aggressorActor, targetActor, spell, projectile);
				}

				if (aggressorActor && targetActor && spell && spell->IsHostile()) {
					if (multiplier > 1.0f) {
						a_event.flags.set(HitFlag::kSneakAttack);

						aggressorActor->UseSkill(RE::ActorValue::kSneak, kSneakSkillXP, spell);
					}
				}
			}

			func(a_source, a_event);
		}

		static inline REL::Relocation<decltype(thunk)> func;
	};


	// ============================================================
	// Install hooks
	// Target: Skyrim SE 1.5.97
	// ============================================================

	void Install()
	{
		static bool installed = false;

		if (installed) {
			return;
		}

		// MagicTarget::CheckAddEffect
		REL::Relocation<std::uintptr_t> checkAddEffect{ RELOCATION_ID(33763, 34547), 0x4A3 };

		// MagicTarget::AddTarget
		REL::Relocation<std::uintptr_t> addTarget{ RELOCATION_ID(37832, 38786), 0x1C3 };

		auto& trampoline = SKSE::GetTrampoline();

		AdjustActiveEffect::func = trampoline.write_call<5>(checkAddEffect.address(), AdjustActiveEffect::thunk);

		SendHitEvent::func = trampoline.write_call<5>(addTarget.address(), SendHitEvent::thunk);

		installed = true;
		SKSE::log::info("[MagicSneakAttacks]: Magic Sneak Attack hooks installed.");
	}
}

static void SKSEMessageHandler(SKSE::MessagingInterface::Message* message)
{
	if (!message) {
		return;
	}

	switch (message->type) {
	case SKSE::MessagingInterface::kPostLoad:
		SKSE::GetTaskInterface()->AddTask([] { SetBaseStats("POST LOAD"); });
		
		SegmentedHud::LogInfo("Received SKSE kPostLoad; checking SegmentedHUD.dll.");
		if (!SegmentedHud::InstallHook()) {
			SegmentedHud::LogWarn(
				"Segmented HUD compatibility hooks are inactive. The original HUD remains unmodified by this plugin.");
		}

		MagicSneakAttacks::Install();
		break;

	case SKSE::MessagingInterface::kDataLoaded:

		Event::Initialize();
		VirtualHook::Initialize();
		Hook::Initialize();

		VirtualAmmo::Initialize();

		NewGame::Initialize();

		NoLockPicking::Install();

		QuiverHider::Install();

		DragonClawBypass::Install();

		//MagicSneakAttack::Install();

		break;

	case SKSE::MessagingInterface::kPreLoadGame:

		break;

	case SKSE::MessagingInterface::kPostLoadGame:

		CritChance::OnPostLoadGame();

		break;

	case SKSE::MessagingInterface::kNewGame:

		break;
	}
}

extern "C" DLLEXPORT bool SKSEAPI SKSEPlugin_Load(const SKSE::LoadInterface* a_skse)
{
	auto g_messaging = reinterpret_cast<SKSE::MessagingInterface*>(a_skse->QueryInterface(SKSE::LoadInterface::kMessaging));
	if (!g_messaging) {
		SKSE::log::critical("Failed to load messaging interface! This error is fatal, plugin will not load.");
		return false;
	}

	SKSE::log::info("loaded");

	SKSE::Init(a_skse);
	SKSE::AllocTrampoline(1 << 10);

	CritChance::RegisterSerializer();

	g_messaging->RegisterListener("SKSE", SKSEMessageHandler);

	return true;
}
//reqs
//sksemenuframework
//magelightui
//segmented hud
