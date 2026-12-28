// Outbound + inbound messaging over simple, terms-of-service-friendly transports:
// Discord/Slack incoming webhooks (send only), a generic JSON webhook (send only),
// Telegram bots (send + receive), and ntfy.sh topics (send + receive).
#pragma once
#include <string>
#include <vector>

namespace messaging {
enum class Kind { DiscordHook, SlackHook, Webhook, Telegram, Ntfy };

struct Account {
    Kind kind;
    std::string name;   // label shown in the list
    std::string a;      // webhook URL, or bot token, or ntfy base URL
    std::string b;      // Telegram chat id, or ntfy topic (unused otherwise)
};
struct Msg { std::string author, text; };

const std::vector<Account>& accounts();
void reload();
void append(const Account&);
void removeAt(int index);

const char* kindName(Kind);
const char* kindTag(Kind);            // "Webhook - send only", "Bot - two-way"
bool canReceive(Kind);
int kindCount();
Kind kindAt(int i);
bool needsTarget(Kind);               // b field required (Telegram chat id / ntfy topic)
const char* targetLabel(Kind);        // what b is
const char* primaryLabel(Kind);       // what a is

// Networked; call inside a job. Return false and fill err on failure.
bool send(const Account&, const std::string& text, std::string& err);
bool poll(int accountIndex, std::vector<Msg>& out, std::string& err);

// Pure helpers, exposed for tests.
namespace detail {
std::string sendUrl(const Account&);
std::string sendBody(const Account&, const std::string& text, std::string& contentType);
std::string pollUrl(const Account&, long long cursor);
bool parseInbound(Kind, const std::string& body, const std::string& chatFilter,
                  std::vector<Msg>& out, long long& cursor);
}
}
