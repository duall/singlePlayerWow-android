#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

using uint8 = std::uint8_t;
using uint32 = std::uint32_t;
using int64 = std::int64_t;

constexpr uint32 UNIT_NPC_FLAG_TRAINER = 16;
constexpr uint32 UNIT_NPC_FLAG_VENDOR = 128;
constexpr uint32 UNIT_NPC_FLAG_GOSSIP = 1;
constexpr uint32 ITEM_FLAG_PLAYERCAST = 64;
constexpr uint32 GOSSIP_ICON_VENDOR = 1;
constexpr uint32 GOSSIP_MAX_MENU_ITEMS = 32;
constexpr uint32 MAX_VENDOR_ITEMS = 150;
constexpr uint32 BUY_ERR_CANT_FIND_ITEM = 1;
constexpr uint32 PLAYERHOOK_ON_BEFORE_SEND_GOSSIP_MENU = 1;
constexpr uint32 PLAYERHOOK_ON_GET_VENDOR_ITEM_PRICE = 2;
constexpr uint32 PLAYERHOOK_ON_BEFORE_BUY_ITEM_FROM_VENDOR = 3;
constexpr uint32 PLAYERHOOK_ON_GET_GOSSIP_NPC_FLAGS = 4;

#define LOG_ERROR(...) (++testErrors)
inline unsigned testErrors = 0;

struct ObjectGuid
{
    uint32 value = 0;
};

namespace Trainer
{
enum class Type { Class, Mount };
struct Trainer
{
    Type type = Type::Class;
    uint32 requirement = 2;
    Type GetTrainerType() const { return type; }
    uint32 GetTrainerRequirement() const { return requirement; }
};
}

struct DataMap
{
    struct Base { virtual ~Base() = default; };
    std::map<std::string, std::unique_ptr<Base>> data;
    template<class T> T* Get(std::string const& key) const
    {
        auto it = data.find(key);
        return it == data.end() ? nullptr : dynamic_cast<T*>(it->second.get());
    }
    template<class T> T* GetDefault(std::string const& key)
    {
        if (T* value = Get<T>(key))
            return value;
        T* value = new T;
        data[key].reset(value);
        return value;
    }
};

struct VendorItemData;
struct Creature
{
    uint32 entry = 1;
    uint32 flags = UNIT_NPC_FLAG_TRAINER;
    DataMap CustomData;
    bool HasNpcFlag(uint32 flag) const { return (flags & flag) != 0; }
    void SetNpcFlag(uint32 flag) { flags |= flag; }
    uint32 GetEntry() const { return entry; }
    ObjectGuid GetGUID() const { return {entry}; }
    VendorItemData const* GetVendorItems() const;
};

struct ItemTemplate
{
    uint32 ItemId = 0, Class = 16, SubClass = 2, DisplayInfoID = 58832, Flags = ITEM_FLAG_PLAYERCAST;
    bool HasFlag(uint32 flag) const { return (Flags & flag) != 0; }
};

struct VendorItem
{
    uint32 item, maxcount, ExtendedCost;
};
struct VendorItemData
{
    std::vector<VendorItem> items;
    std::size_t GetItemCount() const { return items.size(); }
    bool Empty() const { return items.empty(); }
    VendorItem const* GetItem(std::size_t index) const { return index < items.size() ? &items[index] : nullptr; }
};
struct ObjectMgr
{
    std::map<uint32, ItemTemplate> items;
    std::map<uint32, VendorItemData> vendors;
    std::map<uint32, Trainer::Trainer> trainers;
    Trainer::Trainer const* GetTrainer(uint32 id)
    {
        auto it = trainers.find(id);
        return it == trainers.end() ? nullptr : &it->second;
    }
    std::map<uint32, ItemTemplate> const* GetItemTemplateStore() const { return &items; }
    ItemTemplate const* GetItemTemplate(uint32 id) const
    {
        auto it = items.find(id);
        return it == items.end() ? nullptr : &it->second;
    }
    VendorItemData const* GetNpcVendorItemList(uint32 id) const
    {
        auto it = vendors.find(id);
        return it == vendors.end() ? nullptr : &it->second;
    }
    void AddVendorItem(uint32 entry, uint32 item, uint32 maxcount, uint32, uint32 cost, bool)
    {
        vendors[entry].items.push_back({item, maxcount, cost});
    }
};
inline ObjectMgr objectMgr;
inline ObjectMgr* sObjectMgr = &objectMgr;
inline VendorItemData const* Creature::GetVendorItems() const { return sObjectMgr->GetNpcVendorItemList(entry); }

struct GossipMenuItem { uint32 Sender, OptionType; std::string Message; };
struct GossipMenu
{
    std::map<uint32, GossipMenuItem> items;
    std::size_t GetMenuItemCount() const { return items.size(); }
    std::map<uint32, GossipMenuItem> const& GetMenuItems() const { return items; }
    void AddMenuItem(int, uint32, std::string const& message, uint32 sender, uint32 action, std::string const&, uint32)
    {
        items.emplace(static_cast<uint32>(items.size()), GossipMenuItem{sender, action, message});
    }
};
struct PlayerMenu
{
    GossipMenu menu;
    GossipMenu& GetGossipMenu() { return menu; }
};
struct WorldSession
{
    uint32 currentVendor = 0;
    void SendListInventory(ObjectGuid, uint32 entry) { currentVendor = entry; }
    uint32 GetCurrentVendor() const { return currentVendor; }
};
struct Player
{
    uint32 playerClass = 2;
    Creature* creature = nullptr;
    PlayerMenu menu;
    PlayerMenu* PlayerTalkClass = &menu;
    WorldSession session;
    unsigned buyErrors = 0;
    uint8 getClass() const { return static_cast<uint8>(playerClass); }
    WorldSession* GetSession() { return &session; }
    Creature* GetNPCIfCanInteractWith(ObjectGuid guid, uint32 flag)
    {
        return creature && creature->entry == guid.value && creature->HasNpcFlag(flag) ? creature : nullptr;
    }
    void SendBuyError(uint32, Creature*, uint32, uint32) { ++buyErrors; }
};
struct ChatHandler
{
    explicit ChatHandler(WorldSession*) { }
    void SendSysMessage(char const*) { ++testErrors; }
};

struct AllCreatureScript;
struct PlayerScript;
struct WorldScript;
inline AllCreatureScript* creatureScript = nullptr;
inline PlayerScript* playerScript = nullptr;
inline WorldScript* worldScript = nullptr;
struct WorldScript
{
    explicit WorldScript(char const*) { worldScript = this; }
    virtual ~WorldScript() = default;
    virtual void OnStartup() { }
};
struct AllCreatureScript
{
    explicit AllCreatureScript(char const*) { creatureScript = this; }
    virtual ~AllCreatureScript() = default;
    virtual void OnCreatureAddWorld(Creature*) { }
    virtual bool CanCreatureGossipSelect(Player*, Creature*, uint32, uint32) { return false; }
};
struct PlayerScript
{
    PlayerScript(char const*, std::vector<uint32>) { playerScript = this; }
    virtual ~PlayerScript() = default;
    virtual void OnPlayerBeforeSendGossipMenu(Player*, ObjectGuid) { }
    virtual void OnPlayerGetGossipNpcFlags(Player*, Creature*, uint32&) { }
    virtual void OnPlayerGetVendorItemPrice(Player*, Creature*, uint32, ItemTemplate const*, int64&) { }
    virtual void OnPlayerBeforeBuyItemFromVendor(Player*, ObjectGuid, uint32, uint32&, uint8, uint8, uint8) { }
};
