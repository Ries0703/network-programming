#include "game_manager.h"
#include "../common/network_utils.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <iostream>
#include <memory>

GameManager::GameManager(SessionManager &sm) : sessionManager(sm) {}

std::string GameManager::getCurrentTime() {
  time_t now = time(0);
  struct tm tstruct;
  char buf[80];
  tstruct = *localtime(&now);
  strftime(buf, sizeof(buf), "%Y-%m-%d %X", &tstruct);
  return std::string(buf);
}

int GameManager::sendChallenge(int fromFd, const std::string &targetUser) {
  OnlineUser *sender = sessionManager.getUser(fromFd);
  OnlineUser *target = sessionManager.getUserByName(targetUser);

  if (!sender || !target)
    return -1; // User not found
  if (sender->fd == target->fd)
    return -1; // Self challenge
  if (target->status == 1)
    return -1; // Busy

  std::vector<UserInfo> allUsers = sessionManager.getOnlineUsers();
  // Sort by ELO descending to find "Rank"
  std::sort(allUsers.begin(), allUsers.end(),
            [](const UserInfo &a, const UserInfo &b) { return a.elo > b.elo; });

  int senderRank = -1;
  int targetRank = -1;

  for (size_t i = 0; i < allUsers.size(); ++i) {
    if (std::string(allUsers[i].username) == sender->username)
      senderRank = i + 1;
    if (std::string(allUsers[i].username) == target->username)
      targetRank = i + 1;
  }

  if (senderRank == -1 || targetRank == -1)
    return -1;
  if (std::abs(senderRank - targetRank) > 10)
    return -2; // Start Rank Violation

  // Store pending challenge
  pendingChallenges[target->fd] = {sender->fd, target->fd};

  return 0;
}

int GameManager::acceptChallenge(int targetFd,
                                 const std::string &challengerUser,
                                 bool accepted) {
  if (pendingChallenges.find(targetFd) == pendingChallenges.end())
    return -1;

  PendingChallenge pc = pendingChallenges[targetFd];
  pendingChallenges.erase(targetFd);

  OnlineUser *challenger = sessionManager.getUser(pc.challengerFd);
  if (!challenger)
    return -1; // Disconnected

  if (accepted) {
    createGame(challenger->fd, targetFd);
    return 0;
  }
  return 1; // Declined
}

void GameManager::createGame(int fd1, int fd2) {
  OnlineUser *p1 = sessionManager.getUser(fd1);
  OnlineUser *p2 = sessionManager.getUser(fd2);

  if (!p1 || !p2)
    return;

  int roomId = nextRoomId++;
  auto room = std::make_shared<GameRoom>(); // Use shared_ptr
  room->id = roomId;
  room->p1 = p1;
  room->p2 = p2;
  room->p1->status = 1; // Playing
  room->p2->status = 1;
  room->currentTurnFd = p1->fd; // Challenger goes first (or P1)
  room->startTime = getCurrentTime();

  // Log Header
  room->gameLog << "Start: " << room->startTime << "\n";
  room->gameLog << "P1: " << p1->username << " [" << p1->ipAddress
                << "] (X) vs P2: " << p2->username << " [" << p2->ipAddress
                << "] (O)\n";

  rooms[roomId] = room;
  playerToRoomId[fd1] = roomId;
  playerToRoomId[fd2] = roomId;

  // Notify P1
  GameStartPayload p1Load;
  std::strncpy(p1Load.opponent_username, p2->username.c_str(), 32);
  p1Load.opponent_elo = p2->elo;
  p1Load.your_symbol = 1; // X
  sendPacket(fd1, GAME_START, &p1Load, sizeof(p1Load));

  // Notify P2
  GameStartPayload p2Load;
  std::strncpy(p2Load.opponent_username, p1->username.c_str(), 32);
  p2Load.opponent_elo = p1->elo;
  p2Load.your_symbol = 2; // O
  sendPacket(fd2, GAME_START, &p2Load, sizeof(p2Load));
}

int GameManager::processMove(int fd, int x, int y) {
  if (playerToRoomId.find(fd) == playerToRoomId.end())
    return -1;
  int roomId = playerToRoomId[fd];
  auto room = rooms[roomId]; // shared_ptr copy

  if (room->currentTurnFd != fd)
    return -1; // Not your turn

  uint8_t symbol = (fd == room->p1->fd) ? 1 : 2;

  if (!room->board.place(x, y, symbol))
    return -1; // Invalid move

  // Update Log
  room->gameLog << (symbol == 1 ? "P1" : "P2") << ": (" << x << "," << y
                << ")\n";

  // Check Win
  if (room->board.checkWin(x, y)) {
    endGame(roomId, fd, 0);
    return 1; // Win
  }

  // Check Full
  if (room->board.isFull()) {
    endGame(roomId, -1, 0); // Draw
    return 2;               // Draw
  }

  // Switch Turn
  room->currentTurnFd = (fd == room->p1->fd) ? room->p2->fd : room->p1->fd;

  // Forward Move to Opponent
  MovePayload mv = {x, y};
  sendPacket(room->currentTurnFd, MOVE_NOTIFY, &mv, sizeof(mv));

  return 0; // Continue
}

void GameManager::stopGame(int fd) {
  if (playerToRoomId.find(fd) == playerToRoomId.end())
    return;
  int roomId = playerToRoomId[fd];
  auto room = rooms[roomId];

  // Opponent wins
  int winner = (fd == room->p1->fd) ? room->p2->fd : room->p1->fd;
  endGame(roomId, winner, 1); // 1 = Forfeit
}

void GameManager::handleDisconnect(int fd) {
  // If pending challenge, remove
  if (pendingChallenges.count(fd))
    pendingChallenges.erase(fd);

  // If in game, stop game (forfeit)
  stopGame(fd);
}

void GameManager::endGame(int roomId, int winnerFd, int reason) {
  auto room = rooms[roomId]; // shared_ptr

  int p1NewElo = room->p1->elo;
  int p2NewElo = room->p2->elo;

  uint8_t resultId;

  if (winnerFd == -1) { // Draw
    // ELO + 0
    resultId = 0;
    room->gameLog
        << "Result: Draw\n"; // Keep Draw for clarity? User said "Result: P1
                             // Wins" is redundant. Draw might be useful. Let's
                             // remove all "Result:" lines as requested.
    // Actually, user said "Result: P1 Wins" specifically.
    // If I remove it, the log is just moves. That's fine.
  } else if (winnerFd == room->p1->fd) {
    // P1 Wins
    sessionManager.updateElo(room->p1->username, room->p1->elo + 3);
    sessionManager.updateElo(room->p2->username, room->p2->elo - 3);
    p1NewElo += 3;
    p2NewElo -= 3;
    resultId = 1;
  } else {
    // P2 Wins
    sessionManager.updateElo(room->p1->username, room->p1->elo - 3);
    sessionManager.updateElo(room->p2->username, room->p2->elo + 3);
    p1NewElo -= 3;
    p2NewElo += 3;
    resultId = 2;
  }

  room->gameLog << "End: " << getCurrentTime() << "\n";
  std::string fullLog = room->gameLog.str();

  // Send Result Packet + Log
  // P1
  GameEndPayload p1End = {resultId, p1NewElo};
  PacketHeader h1 = {
      GAME_END, static_cast<uint16_t>(sizeof(GameEndPayload) + fullLog.size())};
  sendAll(room->p1->fd, &h1, sizeof(h1));
  sendAll(room->p1->fd, &p1End, sizeof(p1End));
  sendAll(room->p1->fd, fullLog.c_str(), fullLog.size());

  // P2
  GameEndPayload p2End = {resultId, p2NewElo};
  PacketHeader h2 = {
      GAME_END, static_cast<uint16_t>(sizeof(GameEndPayload) + fullLog.size())};
  sendAll(room->p2->fd, &h2, sizeof(h2));
  sendAll(room->p2->fd, &p2End, sizeof(p2End));
  sendAll(room->p2->fd, fullLog.c_str(), fullLog.size());

  // Cleanup
  sessionManager.updateUserStatus(room->p1->username, 0);
  sessionManager.updateUserStatus(room->p2->username, 0);

  playerToRoomId.erase(room->p1->fd);
  playerToRoomId.erase(room->p2->fd);
  rooms.erase(roomId);
}

OnlineUser *GameManager::getOpponent(int fd) {
  if (playerToRoomId.find(fd) == playerToRoomId.end())
    return nullptr;
  auto room = rooms[playerToRoomId[fd]];
  return (room->p1->fd == fd) ? room->p2 : room->p1;
}
