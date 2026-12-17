#include "machine_info.h"

#include <cstdio>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <fstream>
#include <regex>
#include <algorithm>
#include <functional>
#include <cctype>
#include <locale>

#include <json/json.h>

std::string exc_value("invalid");

std::string& rtrim(std::string &s)
{
  s.erase(std::find_if(s.rbegin(),
                       s.rend(),
                       std::not1(std::ptr_fun<int, int>(std::isspace))).base(),
          s.end());
  return s;
}

std::string exec(const char* cmd)
{
  char buffer[128];
  std::string result = "";
  std::shared_ptr<FILE> pipe(popen(cmd, "r"), pclose);
  if (!pipe)
  {
    return exc_value;
  }
  while (!feof(pipe.get()))
  {
      if (fgets(buffer, 128, pipe.get()) != NULL)
          result += buffer;
  }
  rtrim(result);
  return result;
}

std::string read_file(std::string const& filename)
{
  std::ifstream ifs(filename);
  if (!ifs.good())
  {
    return exc_value;
  }
  std::string content((std::istreambuf_iterator<char>(ifs)),
                       std::istreambuf_iterator<char>());
  rtrim(content);
  return content;
}

std::string match_regex(std::string const& input,
                        char const* r_string)
{
  std::regex r(r_string);
  std::smatch sm;
  if (std::regex_search(input, sm, r))
  {
    return sm[1];
  }
  return exc_value;
}

std::string read_dmi(std::string const& name)
{
  std::string result = read_file("/sys/class/dmi/id/" + name);
  if (result == exc_value)
  {
    return read_file("/sys/devices/virtual/dmi/id/" + name);
  }
  return result;
}

bool machine_info_init()
{
  return true;
}

bool machine_info_free()
{
  return false;
}

std::string machine_info_uuid()
{
  std::string result = read_file("/var/lib/dbus/machine-id");
  if (result == exc_value || result.empty())
  {
    // systemd's copy, the dbus one does not exist on every distribution
    return read_file("/etc/machine-id");
  }
  return result;
}

std::string machine_info_model()
{
  return read_dmi("product_name");
}

std::string machine_info_manufacturer()
{
  return read_dmi("sys_vendor");
}

std::string machine_info_display_width()
{
  std::string xrandr = exec("xrandr");
  return match_regex(xrandr, "current (\\d+) x \\d+");
}

std::string machine_info_display_height()
{
  std::string xrandr = exec("xrandr");
  return match_regex(xrandr, "current \\d+ x (\\d+)");
}

std::string machine_info_memory_serial0()
{
  return exc_value;
}

std::string machine_info_motherboard_vendor()
{
  return read_dmi("board_vendor");
}

std::string machine_info_motherboard_name()
{
  return read_dmi("board_name");
}

std::string machine_info_disks_controllerid()
{
  std::string lspci = exec("lspci -n");
  // prefer SATA (0106) so existing values stay the same, then try NVMe (0108)
  std::string result = match_regex(lspci, "..:..\\..\\s0106:\\s(....:....)(\\s|$)");
  if (result == exc_value)
  {
    return match_regex(lspci, "..:..\\..\\s0108:\\s(....:....)(\\s|$)");
  }
  return result;
}


bool is_root_device(Json::Value const& d)
{
  if (!d["mountpoint"].isNull())
  {
    return d["mountpoint"].asString() == "/";
  }
  else if (!d["children"].isNull())
  {
    bool result = false;
    for(auto c: d["children"])
    {
      result |= is_root_device(c);
    }
    return result;
  }
  return false;
}

/* Looks the root device up directly. Needed when lsblk lists another mountpoint
   for it, e.g. /home if both are btrfs subvolumes. */
std::string root_device_serial()
{
  // -s walks from the partition up to the disk, only the disk has a serial
  std::string serials = exec("lsblk -s -n -r -o SERIAL \"$(findmnt -n -v -o SOURCE /)\" 2>/dev/null");
  return match_regex(serials, "(\\S+)");
}

std::string machine_info_disks_vserial()
{
  std::string lsblk_json_string = exec("lsblk --json -o SERIAL,NAME,MOUNTPOINT");
  Json::Value lsblk_json;
  Json::Reader jsonReader;
  if (!jsonReader.parse(lsblk_json_string,
                        lsblk_json))
  {
    return root_device_serial();
  }
  for(auto d: lsblk_json["blockdevices"])
  {
    if (is_root_device(d) && !d["serial"].asString().empty())
    {
      return d["serial"].asString();
    }
  }
  return root_device_serial();
}

std::string machine_info_bios_manufacturer()
{
  return read_dmi("bios_vendor");
}

std::string machine_info_bios_smbbversion()
{
  return machine_info_bios_version();
}

std::string machine_info_bios_serial()
{
  return exc_value;
}

std::string machine_info_bios_description()
{
  return exc_value;
}

std::string machine_info_bios_date()
{
  return read_dmi("bios_date");
}

std::string machine_info_bios_version()
{
  return read_dmi("bios_version");
}

std::string machine_info_processor_name()
{
  std::string cpuinfo = read_file("/proc/cpuinfo");
  if (cpuinfo == exc_value)
  {
    return exc_value;
  }
  return match_regex(cpuinfo, "model name\\s*: (.*)");
}

std::string machine_info_processor_id()
{
  return exc_value;
}

std::string machine_info_os_type()
{
  return exec("uname -s");
}

std::string machine_info_os_version()
{
  return exec("uname -r");
}
