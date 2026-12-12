// What the radial menu holds, as the user has made it, and the file it is kept in.  It knows nothing of ImGui, the terminal or
//  rasfled, so it can be tried by itself and copied into rasfled as it is.
//
//  An entry is one of two kinds:
//
//    INTERNAL   Does something the program itself has.  ACTION says which ("copy", "paste", and whatever else the program offers:
//               rasfled has "corpo" and "theme").  Its name is the action's.
//    COMMAND    Types lines at the console's prompt.  It has a NAME, and:
//                 CD + CD_PATH   first go to a directory: "cd <path>" and Enter.
//                 TEXT           the text to type.
//                 ENTER          press Enter after it.
//                 SUB            it has items of its own (ITEMS).  Choosing it only opens them.
//
//  Choosing an item with SUB items opens them; choosing one of those types what the one it came from started and then its own: a
//  parent "./vtweather" without Enter and the items "" and "--no-color" with Enter give "./vtweather" and "./vtweather --no-color".
//  steps() works out what is typed.
//
//  The file is JSON, written whole each time, to a temporary file and then renamed: a power cut mid-save leaves the old one.

#ifndef RADIAL_CONFIG_H
#define RADIAL_CONFIG_H

#include <string>
#include <vector>

struct MENU_ENTRY
{
  enum class TYPE_OF { INTERNAL, COMMAND };

  TYPE_OF TYPE = TYPE_OF::COMMAND;
  std::string NAME;                     // (command)
  std::string ACTION;                   // (internal)
  bool CD = false;                      // (command)
  std::string CD_PATH;
  std::string TEXT;
  bool ENTER = true;
  bool SUB = false;
  std::vector<MENU_ENTRY> ITEMS = {};   // (command with SUB)
};

class RADIAL_CONFIG
{
  public:

  // Most items in a list, and most lists inside each other.  (More would not fit the screen, or a finger.)
  static const int MAX_ITEMS = 16;
  static const int MAX_DEPTH = 3;

  std::vector<MENU_ENTRY> ITEMS = defaults();

  // The file to keep it in.  Empty (the start): nothing is read or written.  Creates the folder if it is not there.
  void set_file(const std::string &Path) { FILE_NAME = Path; }
  const std::string& file() const { return FILE_NAME; }

  // Read the file.  A file that is not there is not an error (the defaults stay).  A file that cannot be read gives false and a
  //  reason in ERROR, and it is put aside as <file>.bad before anything is saved over it.
  bool load();
  // Write the file.  False and a reason in ERROR if it could not.
  bool save();
  std::string ERROR;

  // Copy and Paste, as it starts.
  static std::vector<MENU_ENTRY> defaults();

  // The list that the entry at Path is in (Path: the place of each along the way down; empty: the top list), and the entry.
  //  nullptr if there is no such.
  std::vector<MENU_ENTRY>* list_of(const std::vector<int> &Path);
  MENU_ENTRY* entry_at(const std::vector<int> &Path);

  // What to type for the entry at the end of Path (each entry on the way down from the top counts): the lines, in order, each with
  //  the Enter that ends it ("\r") where there is one.
  std::vector<std::string> steps(const std::vector<int> &Path);
  static std::vector<std::string> steps_of(const std::vector<const MENU_ENTRY*> &Chain);

  // The JSON, and the items from JSON.  (save() and load() are these and the file.)
  std::string to_json() const;
  bool from_json(const std::string &Text);

  private:

  std::string FILE_NAME;
  bool LOAD_FAILED = false;
};

#endif
