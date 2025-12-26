#include "session_manager.h"
#include <cstring>
#include <fstream>
#include <iostream>

SessionManager::SessionManager(const std::string &dbPath) : dbPath(dbPath) {
  loadAccounts();
}

SessionManager::~SessionManager() { saveAccounts(); }

void SessionManager::loadAccounts() {
  std::ifstream file(dbPath);
  if (!file.is_open())
    return;

  std::string u, p;
  int e;
  while (file >> u >> p >> e) {
    accounts[u] = {u, p, e};
  }
}

void SessionManager::saveAccounts() {
  std::ofstream file(dbPath);
  if (!file.is_open())
    return;

  for (const auto &pair : accounts) {
    file << pair.second.username << " " << pair.second.password << " "
         << pair.second.elo << "\n";
  }
}

int SessionManager::login(int fd, const std::string &username,
                          const std::string &password, const std::string &ip) {
  // Check if already online
  if (isOnline(username))
    return -1; // Already logged in

  if (accounts.find(username) == accounts.end()) {
    // Register new user
    accounts[username] = {username, password, 1000};
    saveAccounts();
  } else {
    // Check password
    if (accounts[username].password != password)
      return -1;
  }

  // Add to online users
  int elo = accounts[username].elo;
  onlineUsers[fd] = {fd, username, ip, elo, 0}; // 0 = IDLE
  return elo;
}

void SessionManager::logout(int fd) {
  if (onlineUsers.count(fd)) {
    onlineUsers.erase(fd);
  }
}

bool SessionManager::isOnline(const std::string &username) const {
  for (const auto &pair : onlineUsers) {
    if (pair.second.username == username)
      return true;
  }
  return false;
}

OnlineUser *SessionManager::getUser(int fd) {
  if (onlineUsers.count(fd))
    return &onlineUsers[fd];
  return nullptr;
}

OnlineUser *SessionManager::getUserByName(const std::string &username) {
  for (auto &pair : onlineUsers) {
    if (pair.second.username == username)
      return &pair.second;
  }
  return nullptr;
}

std::vector<UserInfo> SessionManager::getOnlineUsers() const {
  std::vector<UserInfo> list;
  for (const auto &pair : onlineUsers) {
    UserInfo info;
    std::strncpy(info.username, pair.second.username.c_str(), 31);
    info.username[31] = '\0';
    info.elo = pair.second.elo;
    info.status = pair.second.status;
    list.push_back(info);
  }
  return list;
}

std::vector<UserInfo> SessionManager::getReadyUsers() const {
  std::vector<UserInfo> list;
  for (const auto &pair : onlineUsers) {
    if (pair.second.status == 0) { // IDLE only
      UserInfo info;
      std::strncpy(info.username, pair.second.username.c_str(), 31);
      info.username[31] = '\0';
      info.elo = pair.second.elo;
      info.status = pair.second.status;
      list.push_back(info);
    }
  }
  return list;
}

void SessionManager::updateUserStatus(const std::string &username,
                                      uint8_t status) {
  OnlineUser *u = getUserByName(username);
  if (u)
    u->status = status;
}

void SessionManager::updateElo(const std::string &username, int newElo) {
  if (accounts.count(username)) {
    accounts[username].elo = newElo;
    saveAccounts();

    // Update online user struct too if online
    OnlineUser *u = getUserByName(username);
    if (u)
      u->elo = newElo;
  }
}
