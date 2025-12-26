#ifndef GAME_MANAGER_H
#define GAME_MANAGER_H

#include "../common/board.h"
#include "session_manager.h"
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

struct GameRoom {
  int id;         // using fd of player 1 as ID for simplicity? Or unique ID.
  OnlineUser *p1; // 'X'
  OnlineUser *p2; // 'O'
  Board board;
  int currentTurnFd; // fd of player whose turn it is
  std::stringstream gameLog;
  std::string startTime;
};

class GameManager {
public:
  GameManager(SessionManager &sm);

  // Challenge Logic
  // Returns 0 if sent, -1 if err (rank, busy)
  int sendChallenge(int fromFd, const std::string &targetUser);

  // Returns 0 if game started, -1 if err
  int acceptChallenge(int targetFd, const std::string &challengerUser,
                      bool accepted);

  // Game Logic
  // Returns 0-OK, 1-Win, 2-Draw, -1-Err
  int processMove(int fd, int x, int y);

  // Returns pointer to opponent of fd if in game, else nullptr
  OnlineUser *getOpponent(int fd);

  // Forfeit
  void stopGame(int fd);

  // Handle disconnect during game
  void handleDisconnect(int fd);

private:
  SessionManager &sessionManager;
  std::map<int, std::shared_ptr<GameRoom>>
      rooms; // Map Key: Room ID (often p1->fd or auto inc)
  std::map<int, int> playerToRoomId; // fd -> roomId

  struct PendingChallenge {
    int challengerFd;
    int targetFd;
    // time_t timestamp; // For timeout if needed
  };
  // Map TargetFD -> Challenge info
  std::map<int, PendingChallenge> pendingChallenges;

  int nextRoomId = 1;

  void createGame(int fd1, int fd2);
  void endGame(int roomId, int winnerFd,
               int reason); // reason: 0=Normal, 1=Disconnect/Stop
  std::string getCurrentTime();
};

#endif // GAME_MANAGER_H
