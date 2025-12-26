#include <arpa/inet.h>
#include <cstring>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sys/select.h>
#include <unistd.h>
#include <vector>

#include "../common/network_utils.h"
#include "game_manager.h"
#include "session_manager.h"
#include <algorithm>

#define PORT 8080

std::string getPacketTypeStr(uint16_t type) {
  switch (type) {
  case LOGIN_REQ:
    return "LOGIN_REQ";
  case LOGIN_RES:
    return "LOGIN_RES";
  case LIST_USERS_REQ:
    return "LIST_USERS_REQ";
  case LIST_USERS_RES:
    return "LIST_USERS_RES";
  case CHALLENGE_REQ:
    return "CHALLENGE_REQ";
  case CHALLENGE_RES:
    return "CHALLENGE_RES";
  case CHALLENGE_NOTIFY:
    return "CHALLENGE_NOTIFY";
  case CHALLENGE_DECISION:
    return "CHALLENGE_DECISION";
  case GAME_START:
    return "GAME_START";
  case MOVE_REQ:
    return "MOVE_REQ";
  case MOVE_NOTIFY:
    return "MOVE_NOTIFY";
  case GAME_END:
    return "GAME_END";
  case STOP_GAME_REQ:
    return "STOP_GAME_REQ";
  default:
    return "UNKNOWN(" + std::to_string(type) + ")";
  }
}

void logPacket(int fd, const PacketHeader &header, SessionManager &sessionMgr) {
  auto now = std::time(nullptr);
  auto tm = *std::localtime(&now);

  OnlineUser *user = sessionMgr.getUser(fd);
  std::string identity =
      user ? (std::string(user->username) + " (FD=" + std::to_string(fd) + ")")
           : ("FD=" + std::to_string(fd));

  std::cout << "[" << std::put_time(&tm, "%Y-%m-%d %H:%M:%S") << "] "
            << "Recv " << getPacketTypeStr(header.type) << " from " << identity
            << " (Len=" << header.data_len << ")" << std::endl;
}

int main(int argc, char const *argv[]) {
  int port = PORT;
  if (argc > 1)
    port = std::stoi(argv[1]);

  int server_fd;
  struct sockaddr_in address;
  int opt = 1;
  int addrlen = sizeof(address);

  // 1. Setup Socket
  if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
    perror("socket failed");
    exit(EXIT_FAILURE);
  }

  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR | SO_REUSEPORT, &opt,
                 sizeof(opt))) {
    perror("setsockopt");
    exit(EXIT_FAILURE);
  }

  address.sin_family = AF_INET;
  address.sin_addr.s_addr = INADDR_ANY;
  address.sin_port = htons(port);

  if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
    perror("bind failed");
    exit(EXIT_FAILURE);
  }

  if (listen(server_fd, 5) < 0) {
    perror("listen");
    exit(EXIT_FAILURE);
  }

  std::cout << "Server listening on port " << port << "..." << std::endl;

  // Managers
  SessionManager sessionMgr("accounts.txt");
  GameManager gameMgr(sessionMgr);

  // IO Multiplexing
  fd_set read_fds;
  int max_sd, sd;
  std::vector<int> clients;

  while (true) {
    FD_ZERO(&read_fds);
    FD_SET(server_fd, &read_fds);
    max_sd = server_fd;

    for (int client_fd : clients) {
      FD_SET(client_fd, &read_fds);
      if (client_fd > max_sd)
        max_sd = client_fd;
    }

    // Wait for activity
    int activity = select(max_sd + 1, &read_fds, NULL, NULL, NULL);

    if ((activity < 0) && (errno != EINTR)) {
      std::cout << "select error" << std::endl;
    }

    // 2. New Connection
    if (FD_ISSET(server_fd, &read_fds)) {
      int new_socket;
      if ((new_socket = accept(server_fd, (struct sockaddr *)&address,
                               (socklen_t *)&addrlen)) < 0) {
        perror("accept");
        exit(EXIT_FAILURE);
      }

      std::cout << "New connection: FD=" << new_socket << std::endl;
      clients.push_back(new_socket);
    }

    // 3. IO on existing clients
    for (auto it = clients.begin(); it != clients.end();) {
      sd = *it;

      if (FD_ISSET(sd, &read_fds)) {
        PacketHeader header;
        // Read Header
        if (!recvAll(sd, &header, sizeof(PacketHeader))) {
          // Disconnected
          std::cout << "Client disconnected: " << sd << std::endl;
          gameMgr.handleDisconnect(sd);
          sessionMgr.logout(sd);
          close(sd);
          it = clients.erase(it);
          continue;
        }

        // Read Payload
        std::vector<char> buffer(header.data_len);
        if (header.data_len > 0) {
          if (!recvAll(sd, buffer.data(), header.data_len)) {
            // Error mid-packet
            gameMgr.handleDisconnect(sd);
            sessionMgr.logout(sd);
            close(sd);
            it = clients.erase(it);
            continue;
          }
        }

        // Process Packet
        logPacket(sd, header, sessionMgr);
        switch (header.type) {
        case LOGIN_REQ: {
          LoginPayload *p = (LoginPayload *)buffer.data();
          std::string u(p->username);
          std::string pwd(p->password); // Security Warning: Plaintext

          // Sanitize null termination
          p->username[31] = 0;
          p->password[31] = 0;

          // Get IP
          struct sockaddr_in addr;
          socklen_t addr_size = sizeof(struct sockaddr_in);
          getpeername(sd, (struct sockaddr *)&addr, &addr_size);
          char client_ip[INET_ADDRSTRLEN];
          inet_ntop(AF_INET, &(addr.sin_addr), client_ip, INET_ADDRSTRLEN);
          std::string ipStr(client_ip);

          int elo = sessionMgr.login(sd, p->username, p->password, ipStr);
          LoginResponse res;
          if (elo != -1) {
            res.status = 1;
            std::strcpy(res.message, "Login Successful");
            res.current_elo = elo;
            std::cout << "User logged in: " << p->username << " (ELO: " << elo
                      << ")" << std::endl;
          } else {
            res.status = 0;
            std::strcpy(res.message, "Invalid Creds or Already Logged In");
            res.current_elo = 0;
          }
          sendPacket(sd, LOGIN_RES, &res, sizeof(res));
          break;
        }
        case LIST_USERS_REQ: {
          std::vector<UserInfo> users = sessionMgr.getReadyUsers();
          // Filter self
          OnlineUser *me = sessionMgr.getUser(sd);
          if (me) {
            users.erase(std::remove_if(users.begin(), users.end(),
                                       [me](const UserInfo &u) {
                                         return std::string(u.username) ==
                                                me->username;
                                       }),
                        users.end());
          }

          size_t totalSize = users.size() * sizeof(UserInfo);
          sendPacket(sd, LIST_USERS_RES, users.data(), totalSize);
          break;
        }
        case CHALLENGE_REQ: {
          ChallengeRequest *p = (ChallengeRequest *)buffer.data();
          p->target_username[31] = 0;
          int ret = gameMgr.sendChallenge(sd, p->target_username);

          ChallengeDecision res; // Re-using struct or make a simple res?
          // Protocol: CHALLENGE_RES Response to requester
          // Let's assume sending back status via CHALLENGE_RES
          // But wait, CHALLENGE_RES isn't clearly defined in protocol.h as
          // payload. Let's use a simple byte or string message? Hack: use
          // LoginResponse structure or similar generic "ActionResponse"? Let's
          // send a custom tiny payload
          struct {
            uint8_t code;
            char msg[32];
          } chalRes;
          if (ret == 0) {
            chalRes.code = 1;
            strcpy(chalRes.msg, "Wait...");
            // Notify Target
            OnlineUser *sender = sessionMgr.getUser(sd);
            OnlineUser *target = sessionMgr.getUserByName(p->target_username);
            ChallengeNotify cn;
            strcpy(cn.challenger_username, sender->username.c_str());
            cn.challenger_elo = sender->elo;
            sendPacket(target->fd, CHALLENGE_NOTIFY, &cn, sizeof(cn));

          } else if (ret == -2) {
            chalRes.code = 0;
            strcpy(chalRes.msg, "Rank Gap > 10!");
          } else {
            chalRes.code = 0;
            strcpy(chalRes.msg, "User Busy/Offline");
          }
          sendPacket(sd, CHALLENGE_RES, &chalRes, sizeof(chalRes));
          break;
        }
        case CHALLENGE_DECISION: {
          ChallengeDecision *p = (ChallengeDecision *)buffer.data();
          p->challenger_username[31] = 0;
          int ret =
              gameMgr.acceptChallenge(sd, p->challenger_username, p->accepted);
          // If declined, notify requester?
          if (!p->accepted) {
            OnlineUser *challenger =
                sessionMgr.getUserByName(p->challenger_username);
            if (challenger) {
              struct {
                uint8_t code;
                char msg[32];
              } chalRes;
              chalRes.code = 0;
              strcpy(chalRes.msg, "Declined.");
              sendPacket(challenger->fd, CHALLENGE_RES, &chalRes,
                         sizeof(chalRes));
            }
          }
          break;
        }
        case MOVE_REQ: {
          MovePayload *p = (MovePayload *)buffer.data();
          gameMgr.processMove(sd, p->x, p->y);
          // gameMgr handles notifications
          break;
        }
        case STOP_GAME_REQ: {
          gameMgr.stopGame(sd);
          break;
        }
        default:
          break;
        }
      }

      ++it;
    }
  }

  return 0;
}
