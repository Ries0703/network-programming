#ifndef SESSION_MANAGER_H
#define SESSION_MANAGER_H

#include "../common/protocol.h"
#include <map>
#include <mutex>
#include <string>
#include <vector>

struct Account {
  std::string username;
  std::string password;
  int elo;
};

struct OnlineUser {
  int fd;
  std::string username;
  std::string ipAddress;
  int elo;
  uint8_t status; // 0=IDLE, 1=PLAYING
};

class SessionManager {
public:
  SessionManager(const std::string &dbPath);
  ~SessionManager();

  // Loads accounts from file
  void loadAccounts();
  // Saves accounts to file
  void saveAccounts();

  // Returns ELO if success, -1 if fail
  // If account doesn't exist, registers it automatically
  int login(int fd, const std::string &username, const std::string &password,
            const std::string &ip);

  void logout(int fd);

  bool isOnline(const std::string &username) const;
  OnlineUser *getUser(int fd);
  OnlineUser *getUserByName(const std::string &username);

  std::vector<UserInfo> getOnlineUsers() const; // All online (for Rank)
  std::vector<UserInfo> getReadyUsers() const;  // Only Idle (for Listing)

  void updateUserStatus(const std::string &username, uint8_t status);
  void updateElo(const std::string &username, int newElo);

private:
  std::string dbPath;
  std::map<std::string, Account> accounts;
  std::map<int, OnlineUser> onlineUsers; // fd -> User

  // Although single threaded, good practice to be aware of data ownership
};

#endif // SESSION_MANAGER_H
