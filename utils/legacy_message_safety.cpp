#include "legacy_message_safety.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace pdw { namespace legacy {
namespace {
bool Digit(char ch) { return ch >= '0' && ch <= '9'; }
bool Append(std::string& target, const std::string& value, std::size_t limit)
{
    if (target.size() > limit || value.size() > limit - target.size()) return false;
    target += value;
    return true;
}
bool HasControlChars(const char* text)
{
    if (!text) return false;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p; ++p)
        if (*p < 0x20u) return true;
    return false;
}

bool HasParentTraversal(const char* text)
{
    if (!text) return false;
    const auto isSep = [](char ch) { return ch == '\\' || ch == '/'; };
    const char* p = text;
    while (*p)
    {
        while (isSep(*p)) ++p;
        const char* start = p;
        while (*p && !isSep(*p)) ++p;
        if (p - start == 2 && start[0] == '.' && start[1] == '.') return true;
    }
    return false;
}

bool IsDangerousShellExecutable(const std::string& rawExecutable)
{
    std::string inner = rawExecutable;
    if (inner.size() >= 2 && inner.front() == '"' && inner.back() == '"')
        inner = inner.substr(1, inner.size() - 2);
    const std::size_t sep = inner.find_last_of("\\/");
    std::string base = (sep == std::string::npos) ? inner : inner.substr(sep + 1);
    while (!base.empty() && (base.back() == ' ' || base.back() == '.'))
        base.pop_back();
    for (char& ch : base)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
    if (base == "cmd" || base == "cmd.exe" || base == "command" || base == "command.com")
        return true;
    if (base.size() >= 4)
    {
        const std::string ext = base.substr(base.size() - 4);
        if (ext == ".bat" || ext == ".cmd") return true;
    }
    return false;
}

void SanitizeCommandPlaceholder(std::string& value, bool mobitexMessage)
{
    for (char& ch : value)
    {
        const unsigned char byte = static_cast<unsigned char>(ch);
        if (byte < 0x20u || ch == '"' || ch == '&' || ch == '|' ||
            ch == '<' || ch == '>' || ch == '^' || ch == '%' ||
            (mobitexMessage && ch == '\''))
        {
            ch = ' ';
        }
    }
}

// Far above a normal maximum-length decoded message with its indentation,
// but bounded even if all metadata fields are unexpectedly maximum length.
const std::size_t LogLimit = 1024 * 1024;
const char* const LogOversize = "[Log entry exceeds formatting limit]";
}

const char* DuplicateStatus(bool group)
{
    return group ? "Blocked Duplicate GroupMessage" : "Blocked Duplicate Message";
}

bool LogPath(const char* logFolder, const char* appFolder, const char* name,
    char* destination, std::size_t capacity)
{
    if (!destination || !capacity) return false;
    destination[0] = '\0';
    if (!name || !*name || !logFolder || !appFolder) return false;
    if (HasControlChars(name) || HasControlChars(logFolder) || HasControlChars(appFolder) ||
        HasParentTraversal(name)) return false;
    const auto separator = [](char value) { return value == '\\' || value == '/'; };
    const bool absolute = separator(name[0]) || (name[1] == ':' && separator(name[2]));
    const char* folder = absolute ? "" : (std::strpbrk(name, "\\/") ? appFolder : logFolder);
    const std::size_t length = std::strlen(folder);
    const char* join = length && !separator(folder[length - 1]) ? "\\" : "";
    const int written = std::snprintf(destination, capacity, "%s%s%s", folder, join, name);
    if (written > 0 && static_cast<std::size_t>(written) < capacity) return true;
    destination[0] = '\0';
    return false;
}

bool ReadSettingNumber(const char* input, int base, int minimum, int maximum, int& destination)
{
    if (!input || (base != 10 && base != 16) || minimum < 0 || maximum < minimum) return false;
    if (base == 16 && input[0] == '0' && (input[1] == 'x' || input[1] == 'X')) input += 2;
    if (!*input) return false;
    int value = 0;
    for (; *input; ++input)
    {
        int digit = -1;
        if (Digit(*input)) digit = *input - '0';
        else if (*input >= 'A' && *input <= 'F') digit = *input - 'A' + 10;
        else if (*input >= 'a' && *input <= 'f') digit = *input - 'a' + 10;
        if (digit < 0 || digit >= base || digit > maximum || value > (maximum - digit) / base) return false;
        value = value * base + digit;
    }
    if (value < minimum) return false;
    destination = value;
    return true;
}

std::uint32_t DuplicateChecksum(const std::string& message)
{
    std::uint32_t sum = 0;
    for (std::size_t i = 0; i < message.size(); ++i)
    {
        if (i < 10 && Digit(message[i]))
        {
            std::uint32_t number = 0;
            do { number = number * 10u + static_cast<unsigned>(message[i++] - '0'); }
            while (i < message.size() && i <= 10 && Digit(message[i]));
            sum += number;
            --i;
        }
        else
        {
            // Preserve Windows' legacy signed-char checksum, with defined
            // unsigned arithmetic for formerly overflowing numeric inputs.
            const int byte = static_cast<unsigned char>(message[i]);
            sum += static_cast<std::uint32_t>((byte < 128 ? byte : byte - 256) - 31);
        }
    }
    return (sum & 0xffffu) | (static_cast<std::uint32_t>(message.size()) << 16);
}

std::uint32_t DuplicateAddress(int function, const std::string& address)
{
    const std::string text = std::to_string(function) + address;
    std::size_t pos = 0;
    const bool negative = text[pos] == '-';
    if (negative || text[pos] == '+') ++pos;
    std::uint32_t value = 0;
    while (pos < text.size() && Digit(text[pos]))
        value = value * 10u + static_cast<unsigned>(text[pos++] - '0');
    return negative ? 0u - value : value;
}

bool DuplicateCache::Contains(std::uint32_t address, std::uint32_t checksum,
    std::uint32_t now, std::uint32_t duration) const
{
    for (std::size_t offset = 0; offset < count_; ++offset)
    {
        const Entry& entry = entries_[(first_ + offset) % Capacity];
        if (entry.address == address && entry.checksum == checksum &&
            static_cast<std::uint64_t>(entry.time) + duration > now) return true;
    }
    return false;
}
void DuplicateCache::RemoveFirst()
{
    if (!count_) return;
    entries_[first_] = {};
    first_ = (first_ + 1) % Capacity;
    --count_;
}
void DuplicateCache::Append(std::uint32_t address, std::uint32_t checksum, std::uint32_t now)
{
    if (!address) return; // Zero remains the legacy non-cacheable address.
    if (count_ == Capacity) RemoveFirst();
    entries_[(first_ + count_) % Capacity] = {address, checksum, now};
    ++count_;
}
void DuplicateCache::RejectLast(std::uint32_t checksum)
{
    if (!count_) return;
    Entry& last = entries_[(first_ + count_ - 1) % Capacity];
    if (last.checksum != checksum) return;
    last = {};
    --count_;
}
void DuplicateCache::Expire(std::uint32_t now, std::uint32_t duration)
{
    while (count_ && now > static_cast<std::uint64_t>(entries_[first_].time) + duration) RemoveFirst();
}

std::string LogLine(const MessageFields& fields, const std::string& columns,
    bool acars, bool mobitex, bool linefeed, bool filter, bool wideFlex,
    std::size_t& labelSpacing)
{
    std::string output;
    labelSpacing = 0;
    for (std::size_t col = 1; col <= 7; ++col)
    {
        if (col == 7)
        {
            labelSpacing = output.size();
            if (!Append(output, " ", LogLimit)) return LogOversize;
        }
        if (columns.find(static_cast<char>('0' + col)) == std::string::npos) continue;
        const bool mobitexText = mobitex && filter && !fields[8].empty();
        const std::string& value = fields[col == 7 && !acars && mobitexText ? 8 : col];
        const bool expand = col == 7 && (acars || (mobitex ? mobitexText : linefeed));
        const char marker = acars ? '\x17' : '\xbb';
        if (expand)
        {
            const std::string indent = "\n" + std::string(labelSpacing + 1, ' ');
            for (char ch : value)
                if (!Append(output, ch == marker ? indent : std::string(1, ch), LogLimit))
                    return LogOversize;
        }
        else if (!Append(output, value, LogLimit)) return LogOversize;
        if (col < 7 && !Append(output, " ", LogLimit)) return LogOversize;
        if (col == 1 && wideFlex && fields[1].size() == 7 && !Append(output, "  ", LogLimit))
            return LogOversize;
    }
    return output;
}
void AppendLogLabel(std::string& line, const std::string& label, bool newline, std::size_t spacing)
{
    if (!label.empty())
    {
        if (spacing >= LogLimit || !Append(line, newline ? "\n" + std::string(spacing + 1, ' ') : " ", LogLimit) ||
            !Append(line, label, LogLimit)) line = LogOversize;
    }
    line += '\n';
}

bool CommandLine(const std::string& executable, const std::string& arguments,
    const MessageFields& fields, const std::string& label, int cycle, int frame,
    bool mobitex, std::size_t capacity, std::string& output)
{
    output.clear();
    if (!capacity || executable.empty() || HasControlChars(executable.c_str())) return false;
    std::string quotedExecutable;
    if (executable.front() == '"')
    {
        if (executable.size() < 3 || executable.back() != '"' ||
            executable.find('"', 1) != executable.size() - 1) return false;
        quotedExecutable = executable;
    }
    else
    {
        if (executable.find('"') != std::string::npos) return false;
        if (executable.find_first_of(" \t") != std::string::npos)
            quotedExecutable = "\"" + executable + "\"";
        else
            quotedExecutable = executable;
    }
    if (quotedExecutable.size() >= capacity) return false;
    const bool dangerousExecutable = IsDangerousShellExecutable(quotedExecutable);
    const std::size_t limit = capacity - 1;
    std::string parameters;
    for (std::size_t i = 0; i < arguments.size();)
    {
        std::string value(1, arguments[i]);
        std::size_t consumed = 1;
        if (arguments[i] == '%' && i + 1 < arguments.size())
        {
            const char next = arguments[i + 1];
            // Retain the old numeric-placeholder recognition, including
            // unknown multi-digit tokens, without an unchecked atoi.
            unsigned arg = 0;
            for (std::size_t p = i + 1; p < arguments.size() && Digit(arguments[p]); ++p)
            { arg = arg * 10 + static_cast<unsigned>(arguments[p] - '0'); if (arg > 7) break; }
            if (arg > 0 && arg < 8)
            {
                if (dangerousExecutable) return false;
                value = fields[arg];
                SanitizeCommandPlaceholder(value, mobitex && arg == 7);
                consumed = 2;
            }
            else if (next == '8')
            {
                if (dangerousExecutable) return false;
                value = label;
                SanitizeCommandPlaceholder(value, false);
                consumed = 2;
            }
            else if (next == 'c' || next == 'C' || next == 'r' || next == 'R')
            {
                char number[32];
                std::snprintf(number, sizeof(number), next == 'c' || next == 'C' ? "%02i" : "%03i",
                    next == 'c' || next == 'C' ? cycle : frame);
                value = number;
                consumed = 2;
            }
        }
        if (!Append(parameters, value, limit)) return false;
        i += consumed;
    }
    std::string candidate = quotedExecutable;
    if (!parameters.empty() && (!Append(candidate, " ", limit) || !Append(candidate, parameters, limit))) return false;
    output.swap(candidate);
    return true;
}
} }
