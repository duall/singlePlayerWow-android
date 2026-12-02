#ifndef BYGDOK_ACCOUNT_COLLECTIONS_H
#define BYGDOK_ACCOUNT_COLLECTIONS_H

#include "Define.h"

class Player;

namespace BygdokCollections
{
bool IsHumanPlayer(Player const* player);
bool GuaranteesAvailable();
void Configure();
void Initialize();
void Login(Player* player);
void Snapshot(Player* player);
void Update(Player* player, uint32 diff);
void Learn(Player* player, uint32 spell);
void RecordItem(Player* player, uint32 item);
bool OwnsItem(Player* player, uint32 item);
}

#endif
