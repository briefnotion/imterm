// The radial menu's items and their file (see radial_config.h).

#include "radial_config.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <utility>

#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace
{
  // ---- A small JSON reader, enough for this file.

  struct JSON
  {
    enum class KIND_OF { NONE, BOOL, NUMBER, STRING, ARRAY, OBJECT };
    KIND_OF KIND = KIND_OF::NONE;
    bool BOOL = false;
    std::string STRING;
    std::vector<JSON> ARRAY;
    std::vector<std::pair<std::string, JSON>> OBJECT;

    const JSON* get(const char *Key) const
    {
      for (const auto &member : OBJECT)
      {
        if (member.first == Key)
        {
          return &member.second;
        }
      }
      return nullptr;
    }
    std::string text(const char *Key, const std::string &Otherwise = std::string()) const
    {
      const JSON *found = get(Key);
      return found != nullptr && found->KIND == KIND_OF::STRING ? found->STRING : Otherwise;
    }
    bool flag(const char *Key, bool Otherwise) const
    {
      const JSON *found = get(Key);
      return found != nullptr && found->KIND == KIND_OF::BOOL ? found->BOOL : Otherwise;
    }
  };

  class READER
  {
    public:

    READER(const std::string &Text) : TEXT(Text) {}

    bool read(JSON &Value)
    {
      if (value(Value, 0) == false)
      {
        return false;
      }
      blank();
      if (AT != TEXT.size())
      {
        return fail("something after the end");
      }
      return true;
    }

    std::string WHY;

    private:

    const std::string &TEXT;
    size_t AT = 0;

    bool fail(const char *Why)
    {
      if (WHY.empty())
      {
        WHY = std::string(Why) + " (at byte " + std::to_string(AT) + ")";
      }
      return false;
    }

    void blank()
    {
      while (AT < TEXT.size() && (TEXT[AT] == ' ' || TEXT[AT] == '\t' || TEXT[AT] == '\n' || TEXT[AT] == '\r'))
      {
        AT++;
      }
    }

    bool word(const char *Word)
    {
      const std::string w = Word;
      if (TEXT.compare(AT, w.size(), w) == 0)
      {
        AT += w.size();
        return true;
      }
      return false;
    }

    static void utf8(std::string &Out, unsigned Code)
    {
      if (Code < 0x80)
      {
        Out += (char)Code;
      }
      else if (Code < 0x800)
      {
        Out += (char)(0xC0 | (Code >> 6));
        Out += (char)(0x80 | (Code & 0x3F));
      }
      else
      {
        Out += (char)(0xE0 | (Code >> 12));
        Out += (char)(0x80 | ((Code >> 6) & 0x3F));
        Out += (char)(0x80 | (Code & 0x3F));
      }
    }

    bool string(std::string &Out)
    {
      AT++;                                             // the opening quote
      while (AT < TEXT.size())
      {
        const char c = TEXT[AT++];
        if (c == '"')
        {
          return true;
        }
        if (c != '\\')
        {
          Out += c;
          continue;
        }
        if (AT >= TEXT.size())
        {
          break;
        }
        const char e = TEXT[AT++];
        switch (e)
        {
          case 'n': Out += '\n'; break;
          case 't': Out += '\t'; break;
          case 'r': Out += '\r'; break;
          case 'b': Out += '\b'; break;
          case 'f': Out += '\f'; break;
          case 'u':
          {
            if (AT + 4 > TEXT.size())
            {
              return fail("a broken \\u");
            }
            char *end = nullptr;
            const std::string digits = TEXT.substr(AT, 4);
            const unsigned long code = std::strtoul(digits.c_str(), &end, 16);
            if (*end != '\0')
            {
              return fail("a broken \\u");
            }
            AT += 4;
            utf8(Out, (unsigned)code);                  // (a letter outside the first plane is not made whole: not needed here)
            break;
          }
          default: Out += e; break;                     // " \ /
        }
      }
      return fail("a text that does not end");
    }

    bool value(JSON &Value, int Depth)
    {
      if (Depth > 32)
      {
        return fail("nested too deep");
      }
      blank();
      if (AT >= TEXT.size())
      {
        return fail("the end too soon");
      }
      const char c = TEXT[AT];
      if (c == '{')
      {
        AT++;
        Value.KIND = JSON::KIND_OF::OBJECT;
        blank();
        if (AT < TEXT.size() && TEXT[AT] == '}')
        {
          AT++;
          return true;
        }
        for (;;)
        {
          blank();
          if (AT >= TEXT.size() || TEXT[AT] != '"')
          {
            return fail("a name was expected");
          }
          std::pair<std::string, JSON> member;
          if (string(member.first) == false)
          {
            return false;
          }
          blank();
          if (AT >= TEXT.size() || TEXT[AT] != ':')
          {
            return fail("a : was expected");
          }
          AT++;
          if (value(member.second, Depth + 1) == false)
          {
            return false;
          }
          Value.OBJECT.push_back(std::move(member));
          blank();
          if (AT < TEXT.size() && TEXT[AT] == ',')
          {
            AT++;
            continue;
          }
          if (AT < TEXT.size() && TEXT[AT] == '}')
          {
            AT++;
            return true;
          }
          return fail("a , or } was expected");
        }
      }
      if (c == '[')
      {
        AT++;
        Value.KIND = JSON::KIND_OF::ARRAY;
        blank();
        if (AT < TEXT.size() && TEXT[AT] == ']')
        {
          AT++;
          return true;
        }
        for (;;)
        {
          JSON item;
          if (value(item, Depth + 1) == false)
          {
            return false;
          }
          Value.ARRAY.push_back(std::move(item));
          blank();
          if (AT < TEXT.size() && TEXT[AT] == ',')
          {
            AT++;
            continue;
          }
          if (AT < TEXT.size() && TEXT[AT] == ']')
          {
            AT++;
            return true;
          }
          return fail("a , or ] was expected");
        }
      }
      if (c == '"')
      {
        Value.KIND = JSON::KIND_OF::STRING;
        return string(Value.STRING);
      }
      if (word("true"))
      {
        Value.KIND = JSON::KIND_OF::BOOL;
        Value.BOOL = true;
        return true;
      }
      if (word("false"))
      {
        Value.KIND = JSON::KIND_OF::BOOL;
        return true;
      }
      if (word("null"))
      {
        return true;
      }
      if (c == '-' || (c >= '0' && c <= '9'))
      {
        Value.KIND = JSON::KIND_OF::NUMBER;
        while (AT < TEXT.size() && (TEXT[AT] == '-' || TEXT[AT] == '+' || TEXT[AT] == '.' || TEXT[AT] == 'e' || TEXT[AT] == 'E' ||
                                    (TEXT[AT] >= '0' && TEXT[AT] <= '9')))
        {
          AT++;
        }
        return true;
      }
      return fail("something that is not JSON");
    }
  };

  // ---- Writing

  void write_string(std::string &Out, const std::string &Text)
  {
    Out += '"';
    for (const char c : Text)
    {
      switch (c)
      {
        case '"': Out += "\\\""; break;
        case '\\': Out += "\\\\"; break;
        case '\n': Out += "\\n"; break;
        case '\r': Out += "\\r"; break;
        case '\t': Out += "\\t"; break;
        default:
          if ((unsigned char)c < 0x20)
          {
            char code[8];
            std::snprintf(code, sizeof code, "\\u%04x", (unsigned)(unsigned char)c);
            Out += code;
          }
          else
          {
            Out += c;
          }
      }
    }
    Out += '"';
  }

  void write_entries(std::string &Out, const std::vector<MENU_ENTRY> &Items, int Indent)
  {
    const std::string pad((size_t)Indent * 2, ' ');
    Out += "[";
    for (size_t i = 0; i < Items.size(); i++)
    {
      const MENU_ENTRY &e = Items[i];
      Out += i == 0 ? "\n" : ",\n";
      Out += pad + "  {";
      if (e.TYPE == MENU_ENTRY::TYPE_OF::INTERNAL)
      {
        Out += "\"type\": \"internal\", \"action\": ";
        write_string(Out, e.ACTION);
      }
      else
      {
        Out += "\"type\": \"command\", \"name\": ";
        write_string(Out, e.NAME);
        Out += std::string(", \"cd\": ") + (e.CD ? "true" : "false") + ", \"cd_path\": ";
        write_string(Out, e.CD_PATH);
        Out += ", \"text\": ";
        write_string(Out, e.TEXT);
        Out += std::string(", \"enter\": ") + (e.ENTER ? "true" : "false");
        Out += std::string(", \"sub\": ") + (e.SUB ? "true" : "false");
        if (e.SUB)
        {
          Out += ", \"items\": ";
          write_entries(Out, e.ITEMS, Indent + 2);
        }
      }
      Out += "}";
    }
    Out += Items.empty() ? "]" : "\n" + pad + "]";
  }

  // ---- Reading entries

  std::string shorter(const std::string &Text, size_t Most)
  {
    return Text.size() <= Most ? Text : Text.substr(0, Most);
  }

  void read_entries(const JSON &Array, std::vector<MENU_ENTRY> &Out, int Depth)
  {
    if (Array.KIND != JSON::KIND_OF::ARRAY || Depth > RADIAL_CONFIG::MAX_DEPTH)
    {
      return;
    }
    for (const JSON &item : Array.ARRAY)
    {
      if (item.KIND != JSON::KIND_OF::OBJECT || (int)Out.size() >= RADIAL_CONFIG::MAX_ITEMS)
      {
        continue;
      }
      const std::string type = item.text("type");
      MENU_ENTRY entry;
      if (type == "internal")
      {
        entry.TYPE = MENU_ENTRY::TYPE_OF::INTERNAL;
        entry.ACTION = shorter(item.text("action"), 40);
        if (entry.ACTION.empty())
        {
          continue;
        }
      }
      else if (type == "command")
      {
        entry.NAME = shorter(item.text("name"), 60);
        entry.CD = item.flag("cd", false);
        entry.CD_PATH = shorter(item.text("cd_path"), 1000);
        entry.TEXT = shorter(item.text("text"), 2000);
        entry.ENTER = item.flag("enter", true);
        entry.SUB = item.flag("sub", false) && Depth < RADIAL_CONFIG::MAX_DEPTH;
        if (entry.SUB)
        {
          const JSON *items = item.get("items");
          if (items != nullptr)
          {
            read_entries(*items, entry.ITEMS, Depth + 1);
          }
        }
      }
      else
      {
        continue;
      }
      Out.push_back(std::move(entry));
    }
  }

  // What may be typed: no control characters (a tab is allowed), whatever the file holds.
  std::string typeable(const std::string &Text)
  {
    std::string out;
    for (const char c : Text)
    {
      if ((unsigned char)c >= 0x20 || c == '\t')
      {
        out += c;
      }
    }
    return out;
  }
}

std::vector<MENU_ENTRY> RADIAL_CONFIG::defaults()
{
  std::vector<MENU_ENTRY> items(2);
  items[0].TYPE = items[1].TYPE = MENU_ENTRY::TYPE_OF::INTERNAL;
  items[0].ACTION = "copy";
  items[1].ACTION = "paste";
  return items;
}

std::string RADIAL_CONFIG::to_json() const
{
  std::string out = "{\n  \"version\": 1,\n  \"items\": ";
  write_entries(out, ITEMS, 1);
  out += "\n}\n";
  return out;
}

bool RADIAL_CONFIG::from_json(const std::string &Text)
{
  JSON root;
  READER reader(Text);
  if (reader.read(root) == false)
  {
    ERROR = reader.WHY;
    return false;
  }
  const JSON *items = root.KIND == JSON::KIND_OF::OBJECT ? root.get("items") : nullptr;
  if (items == nullptr || items->KIND != JSON::KIND_OF::ARRAY)
  {
    ERROR = "no \"items\" list";
    return false;
  }
  std::vector<MENU_ENTRY> read;
  read_entries(*items, read, 1);
  ITEMS = std::move(read);
  return true;
}

bool RADIAL_CONFIG::load()
{
  ERROR.clear();
  LOAD_FAILED = false;
  if (FILE_NAME.empty())
  {
    return true;
  }

  FILE *file = std::fopen(FILE_NAME.c_str(), "rb");
  if (file == nullptr)
  {
    return true;                                        // none yet
  }
  std::string text;
  char buffer[4096];
  size_t got = 0;
  while ((got = std::fread(buffer, 1, sizeof buffer, file)) > 0 && text.size() < (1u << 20))
  {
    text.append(buffer, got);
  }
  std::fclose(file);

  if (from_json(text) == false)
  {
    ERROR = FILE_NAME + ": " + ERROR;
    LOAD_FAILED = true;
    return false;
  }
  return true;
}

bool RADIAL_CONFIG::save()
{
  ERROR.clear();
  if (FILE_NAME.empty())
  {
    return true;
  }

  std::error_code ignored;
  const std::filesystem::path path(FILE_NAME);
  if (path.has_parent_path())
  {
    std::filesystem::create_directories(path.parent_path(), ignored);
  }
  if (LOAD_FAILED)                                      // what could not be read is kept, not written over
  {
    std::filesystem::rename(path, FILE_NAME + ".bad", ignored);
    LOAD_FAILED = false;
  }

  const std::string temporary = FILE_NAME + ".tmp";
  const std::string text = to_json();
#ifdef _WIN32
  // (Windows: the file is written whole and flushed to the disk, then moved over the old one; std::filesystem::rename replaces it.)
  bool good = false;
  {
    FILE *out = std::fopen(temporary.c_str(), "wb");
    if (out == nullptr)
    {
      ERROR = "cannot write " + temporary;
      return false;
    }
    good = std::fwrite(text.data(), 1, text.size(), out) == text.size();
    good = good && std::fflush(out) == 0 && _commit(_fileno(out)) == 0;
    good = (std::fclose(out) == 0) && good;
  }
  std::error_code moved;
  if (good)
  {
    std::filesystem::rename(temporary, FILE_NAME, moved);
  }
  if (good == false || moved)
  {
    std::remove(temporary.c_str());
    ERROR = "cannot save " + FILE_NAME;
    return false;
  }
  return true;
#else
  const int fd = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  if (fd < 0)
  {
    ERROR = "cannot write " + temporary;
    return false;
  }
  size_t done = 0;
  bool good = true;
  while (done < text.size())
  {
    const ssize_t n = ::write(fd, text.data() + done, text.size() - done);
    if (n <= 0)
    {
      good = false;
      break;
    }
    done += (size_t)n;
  }
  good = good && ::fsync(fd) == 0;
  good = (::close(fd) == 0) && good;
  if (good == false || std::rename(temporary.c_str(), FILE_NAME.c_str()) != 0)
  {
    ::unlink(temporary.c_str());
    ERROR = "cannot save " + FILE_NAME;
    return false;
  }
  return true;
#endif
}

std::vector<MENU_ENTRY>* RADIAL_CONFIG::list_of(const std::vector<int> &Path)
{
  std::vector<MENU_ENTRY> *list = &ITEMS;
  for (size_t i = 0; i + 1 < Path.size(); i++)
  {
    if (Path[i] < 0 || Path[i] >= (int)list->size())
    {
      return nullptr;
    }
    list = &(*list)[(size_t)Path[i]].ITEMS;
  }
  return list;
}

MENU_ENTRY* RADIAL_CONFIG::entry_at(const std::vector<int> &Path)
{
  std::vector<MENU_ENTRY> *list = list_of(Path);
  if (list == nullptr || Path.empty() || Path.back() < 0 || Path.back() >= (int)list->size())
  {
    return nullptr;
  }
  return &(*list)[(size_t)Path.back()];
}

std::vector<std::string> RADIAL_CONFIG::steps(const std::vector<int> &Path)
{
  std::vector<const MENU_ENTRY*> chain;
  std::vector<int> so_far;
  for (const int place : Path)
  {
    so_far.push_back(place);
    const MENU_ENTRY *entry = entry_at(so_far);
    if (entry == nullptr)
    {
      return {};
    }
    chain.push_back(entry);
  }
  return steps_of(chain);
}

std::vector<std::string> RADIAL_CONFIG::steps_of(const std::vector<const MENU_ENTRY*> &Chain)
{
  std::vector<std::string> lines;
  std::string line;                                     // typed and not yet ended with Enter
  bool open = false;

  for (const MENU_ENTRY *entry : Chain)
  {
    if (entry->TYPE != MENU_ENTRY::TYPE_OF::COMMAND)
    {
      continue;
    }
    // A change of directory goes on a line of its own, so only where no line is half typed.
    const std::string path = typeable(entry->CD_PATH);
    if (entry->CD && path.empty() == false && open == false)
    {
      lines.push_back("cd " + path + "\r");
    }
    const std::string text = typeable(entry->TEXT);
    if (text.empty() == false)
    {
      line += (open ? " " : "") + text;
      open = true;
    }
    if (entry->ENTER)
    {
      lines.push_back(line + "\r");
      line.clear();
      open = false;
    }
  }
  if (open)
  {
    lines.push_back(line);                              // left for the user to finish
  }
  return lines;
}
