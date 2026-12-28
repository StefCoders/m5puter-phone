// Discord over its bot REST API: list channels, read and send messages.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace discord {
struct Channel { std::string id, name, server; };
struct Message { std::string id, author, text; int64_t time = 0; bool mine = false; };

bool configured();
void loadChannels();                      // also checks the token
void openChannel(int index);
void closeChannel();
void poll();                              // fetches new messages when due
void send(const std::string& text);
void disconnect();                        // leaves the app: closes the connection

const std::vector<Channel>& channels();
const std::vector<Message>& messages();   // oldest first
int current();
bool loading();
std::string error();
std::string botName();
int version();
}
