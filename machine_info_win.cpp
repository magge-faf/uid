#include "machine_info.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include <unicode/unistr.h>

#define _WIN32_DCOM
#define _WIN32_WINNT 0x0600
#include <iostream>
#include <windows.h>
#include <wbemidl.h>
#include <comdef.h>
#include <winuser.h>

std::string exc_value("invalid");

IWbemServices *pSvc(NULL);
IWbemLocator *pLoc(NULL);
bool com_initialized(false);

bool machine_info_init()
{
  /* https://msdn.microsoft.com/en-us/library/aa390423(v=vs.85).aspx */
  HRESULT hres;

  // Step 1: --------------------------------------------------
  // Initialize COM. ------------------------------------------
  hres =  CoInitializeEx(0, COINIT_MULTITHREADED);
  if (FAILED(hres))
  {
      std::cerr << "Failed to initialize COM library. Error code = 0x"
                << std::hex
                << hres
                << std::endl;
      return false;
  }
  com_initialized = true;

  // Step 2: --------------------------------------------------
  // Set general COM security levels --------------------------

  hres =  CoInitializeSecurity(NULL,
                               -1,                          // COM authentication
                               NULL,                        // Authentication services
                               NULL,                        // Reserved
                               RPC_C_AUTHN_LEVEL_DEFAULT,   // Default authentication
                               RPC_C_IMP_LEVEL_IMPERSONATE, // Default Impersonation
                               NULL,                        // Authentication info
                               EOAC_NONE,                   // Additional capabilities
                               NULL                         // Reserved
                               );

  if (FAILED(hres))
  {
    std::cerr << "Failed to initialize security. Error code = 0x"
              << std::hex
              << hres
              << std::endl;
    return false;                    // Program has failed.
  }

  // Step 3: ---------------------------------------------------
  // Obtain the initial locator to WMI -------------------------

  hres = CoCreateInstance(CLSID_WbemLocator,
                          NULL,
                          CLSCTX_ALL,
                          IID_PPV_ARGS(&pLoc));

  if (FAILED(hres))
  {
    std::cerr << "Failed to create IWbemLocator object."
        << " Err code = 0x"
        << std::hex
        << hres
        << std::endl;
    pLoc = NULL;
    return false;
  }

  // Step 4: -----------------------------------------------------
  // Connect to WMI through the IWbemLocator::ConnectServer method

  // Connect to the root\cimv2 namespace with
  // the current user and obtain pointer pSvc
  // to make IWbemServices calls.
  //BSTR wmiNamespace(L"root\\cimv2");
  hres = pLoc->ConnectServer(BSTR(L"root\\cimv2"),          // Object path of WMI namespace
                             NULL,                          // User name. NULL = current user
                             NULL,                          // User password. NULL = current
                             NULL,                          // Locale. NULL indicates current
                             WBEM_FLAG_CONNECT_USE_MAX_WAIT,// Security flags.
                             NULL,                          // Authority (for example, Kerberos)
                             NULL,                          // Context object
                             &pSvc                          // pointer to IWbemServices proxy
                             );

  if (FAILED(hres))
  {
    std::cerr << "Could not connect. Error code = 0x"
              << std::hex
              << hres
              << std::endl;
    pSvc = NULL;
    return false;
  }

  // Step 5: --------------------------------------------------
  // Set security levels on the proxy -------------------------

  hres = CoSetProxyBlanket(pSvc,                        // Indicates the proxy to set
                           RPC_C_AUTHN_WINNT,           // RPC_C_AUTHN_xxx
                           RPC_C_AUTHZ_NONE,            // RPC_C_AUTHZ_xxx
                           NULL,                        // Server principal name
                           RPC_C_AUTHN_LEVEL_CALL,      // RPC_C_AUTHN_LEVEL_xxx
                           RPC_C_IMP_LEVEL_IMPERSONATE, // RPC_C_IMP_LEVEL_xxx
                           NULL,                        // client identity
                           EOAC_NONE                    // proxy capabilities
                        );

  if (FAILED(hres))
  {
    std::cerr << "Could not set proxy blanket. Error code = 0x"
              << std::hex
              << hres
              << std::endl;
    // Queries through this proxy would fail, so fall back to the non-WMI sources
    pSvc->Release();
    pSvc = NULL;
    return false;
  }
  return true;
}

bool machine_info_free()
{
  if (pSvc != NULL)
  {
    pSvc->Release();
    pSvc = NULL;
  }
  if (pLoc != NULL)
  {
    pLoc->Release();
    pLoc = NULL;
  }
  if (com_initialized)
  {
    CoUninitialize();
    com_initialized = false;
  }
  return true;
}

std::vector<std::string> read_wmi_values(std::wstring const& table,
                                         std::wstring const& property,
                                         std::wstring const& filter = std::wstring())
{
  std::vector<std::string> result;
  if (pSvc == NULL)
  {
    std::cerr << "WMI uninitilized. Call machine_info_init() first" << std::endl;
    return result;
  }

  std::wstring query(L"SELECT * FROM ");
  query += table;

  if (filter.size())
  {
    query += L" WHERE ";
    query += filter;
  }

  IEnumWbemClassObject* pEnumerator = NULL;

  HRESULT hres;
  hres = pSvc->ExecQuery(
      BSTR(L"WQL"),
      (wchar_t*)query.c_str(),
      WBEM_FLAG_FORWARD_ONLY,
      NULL,
      &pEnumerator);

  if (FAILED(hres))
  {
      std::wcerr << "Query for "
                << table
                << "."
                << property.c_str()
                << " failed."
                << " Error code = 0x"
                << std::hex
                << hres
                << std::endl;
      return result;               // Program has failed.
  }

  // Step 7: -------------------------------------------------
  // Get the data from the query in step 6 -------------------

  IWbemClassObject *pclsObj = NULL;
  ULONG numElems = 0;

  // Next() leaves pclsObj unusable on errors, so only continue on success
  while((hres = pEnumerator->Next(WBEM_INFINITE,
                                  1,
                                  &pclsObj,
                                  &numElems)) == WBEM_S_NO_ERROR)
  {
      VARIANT vtProp;
      VariantInit(&vtProp);

      // Get the value of the Name property
      hres = pclsObj->Get(property.c_str(), 0, &vtProp, 0, 0);

      if (FAILED(hres))
      {
          std::wcerr << "Getting property "
                     << table
                     << "."
                     << property.c_str()
                     << " failed."
                     << " Error code = 0x"
                     << std::hex
                     << hres
                     << " query "
                     << query.c_str()
                     << std::endl;
          pclsObj->Release();
          break;
      }

      if (vtProp.vt == VT_BSTR)
      {
        std::string propString;
        icu::UnicodeString(vtProp.bstrVal).toUTF8String(propString);
        result.push_back(propString);
      }
      else if (vtProp.vt == VT_I4)
      {
        result.push_back(std::to_string(vtProp.lVal));
      }

      VariantClear(&vtProp);

      pclsObj->Release();
      pclsObj = NULL;
  }
  if (FAILED(hres))
  {
    std::wcerr << "Reading " << table << "." << property
               << " failed. Error code = 0x" << std::hex << hres << std::endl;
  }
  pEnumerator->Release();
  return result;
}

std::string wmi_value(std::wstring const& table,
                      std::wstring const& property,
                      std::wstring const& filter = std::wstring())
{
  if (pSvc == NULL)
  {
    return exc_value;
  }
  std::vector<std::string> values = read_wmi_values(table,
                                property,
                                filter);

  if (values.size())
  {
    return values.front();
  }
  return exc_value;
}

/* Sources that work without WMI. They yield the same text as the matching WMI
   property, so the values do not depend on whether WMI happens to work. */

const wchar_t* const BIOS_KEY = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
const wchar_t* const CPU_KEY = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";

std::string registry_value(wchar_t const* key, wchar_t const* name)
{
  wchar_t buffer[512];
  DWORD size = sizeof(buffer);
  if (RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ,
                   NULL, buffer, &size) != ERROR_SUCCESS)
  {
    return exc_value;
  }
  std::string result;
  icu::UnicodeString(buffer).toUTF8String(result);
  return result.empty() ? exc_value : result;
}

std::string wmi_or_registry(std::wstring const& table,
                            std::wstring const& property,
                            wchar_t const* key,
                            wchar_t const* name)
{
  std::string value = wmi_value(table, property);
  return value == exc_value ? registry_value(key, name) : value;
}

/* True for texts vendors leave in SMBIOS instead of a real serial number */
bool is_placeholder(std::string value)
{
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  value.erase(0, value.find_first_not_of(" \t"));
  value.erase(value.find_last_not_of(" \t") + 1);

  // empty, or one repeated character such as 00000000
  if (value.find_first_not_of(value.empty() ? ' ' : value[0]) == std::string::npos)
  {
    return true;
  }
  static const char* const placeholders[] = {
    "invalid", "to be filled by o.e.m.", "to be filled by o.e.m", "o.e.m.",
    "default string", "system serial number", "base board serial number",
    "serial number", "not specified", "not applicable", "not available",
    "n/a", "none", "unknown", "123456789", "0123456789"
  };
  return std::find(std::begin(placeholders), std::end(placeholders), value)
         != std::end(placeholders);
}

std::string machine_info_uuid()
{
  return wmi_value(L"Win32_ComputerSystemProduct",
                   L"UUID");
}

std::string machine_info_model()
{
  return wmi_or_registry(L"Win32_ComputerSystem", L"Model",
                         BIOS_KEY, L"SystemProductName");
}

std::string machine_info_manufacturer()
{
  return wmi_or_registry(L"Win32_ComputerSystem", L"Manufacturer",
                         BIOS_KEY, L"SystemManufacturer");
}

std::string machine_info_display_width()
{
  SetProcessDPIAware();
  return std::to_string(GetSystemMetrics(SM_CXSCREEN));
}

std::string machine_info_display_height()
{
  SetProcessDPIAware();
  return std::to_string(GetSystemMetrics(SM_CYSCREEN));
}

std::string machine_info_memory_serial0()
{
  return wmi_value(L"Win32_PhysicalMemory",
                   L"SerialNumber");
}

std::string machine_info_motherboard_vendor()
{
  return wmi_or_registry(L"Win32_BaseBoard", L"Manufacturer",
                         BIOS_KEY, L"BaseBoardManufacturer");
}

std::string machine_info_motherboard_name()
{
  return wmi_or_registry(L"Win32_BaseBoard", L"Product",
                         BIOS_KEY, L"BaseBoardProduct");
}

std::string machine_info_disks_controllerid()
{
  return wmi_value(L"Win32_IDEController",
                   L"DeviceID");
}

std::string machine_info_disks_vserial()
{
  std::string value = wmi_value(L"Win32_LogicalDisk",
                                L"VolumeSerialNumber",
                                L"DeviceID=\"C:\"");
  DWORD serial = 0;
  if (value == exc_value &&
      GetVolumeInformationW(L"C:\\", NULL, 0, &serial, NULL, NULL, NULL, 0))
  {
    char buffer[9];
    snprintf(buffer, sizeof(buffer), "%08lX", static_cast<unsigned long>(serial));
    return buffer;
  }
  return value;
}

std::string machine_info_bios_manufacturer()
{
  return wmi_or_registry(L"Win32_BIOS", L"Manufacturer",
                         BIOS_KEY, L"BIOSVendor");
}

std::string machine_info_bios_smbbversion()
{
  return wmi_or_registry(L"Win32_BIOS", L"SMBIOSBIOSVersion",
                         BIOS_KEY, L"BIOSVersion");
}

std::string machine_info_bios_serial()
{
  std::string value = wmi_value(L"Win32_BIOS",
                                L"SerialNumber");
  if (!is_placeholder(value))
  {
    return value;
  }
  // Self-built PCs rarely have a BIOS serial, but the mainboard usually has one
  value = wmi_value(L"Win32_BaseBoard",
                    L"SerialNumber");
  return is_placeholder(value) ? exc_value : value;
}

std::string machine_info_bios_description()
{
  return wmi_value(L"Win32_BIOS",
                   L"Description");
}

std::string machine_info_bios_date()
{
  std::string value = wmi_value(L"Win32_BIOS",
                                L"ReleaseDate");
  if (value == exc_value)
  {
    // MM/DD/YYYY, convert to the CIM datetime format WMI uses
    std::string date = registry_value(BIOS_KEY, L"BIOSReleaseDate");
    if (date.size() == 10 && date[2] == '/' && date[5] == '/')
    {
      return date.substr(6, 4) + date.substr(0, 2) + date.substr(3, 2)
             + "000000.000000+000";
    }
  }
  return value;
}

std::string machine_info_bios_version()
{
  return wmi_value(L"Win32_BIOS",
                   L"Version");
}

std::string machine_info_processor_name()
{
  return wmi_or_registry(L"Win32_Processor", L"Name",
                         CPU_KEY, L"ProcessorNameString");
}

std::string machine_info_processor_id()
{
  return wmi_value(L"Win32_Processor",
                   L"ProcessorId");
}

std::string machine_info_os_type()
{
  return "Windows";
}

std::string machine_info_os_version()
{
  return wmi_value(L"Win32_OperatingSystem",
                   L"Version");
}
