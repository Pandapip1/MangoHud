#include "smc.h"

#include <IOKit/IOKitLib.h>
#include <array>
#include <cstring>

namespace darwin {

namespace {

constexpr const char* smc_service = "AppleSMC";
constexpr uint32_t handle_event_selector = 2;
constexpr uint8_t read_key_command = 5;
constexpr uint8_t key_from_index_command = 8;
constexpr uint8_t key_info_command = 9;
constexpr size_t key_length = 4;
constexpr const char* key_count_key = "#KEY";

struct version {
   char major, minor, build, reserved;
   uint16_t release;
};

struct power_limit {
   uint16_t version, length;
   uint32_t cpu, gpu, memory;
};

struct key_info {
   uint32_t data_size;
   uint32_t data_type;
   uint8_t attributes;
};

constexpr size_t smc_struct_size = 80;

struct key_data {
   uint32_t key;
   version vers;
   power_limit limits;
   key_info info;
   uint8_t result;
   uint8_t status;
   uint8_t command;
   uint32_t index;
   std::array<uint8_t, 32> bytes;
};

static_assert(sizeof(key_data) == smc_struct_size, "AppleSMC expects this exact layout");

constexpr uint32_t four_cc(const char (&text)[key_length + 1])
{
   return (uint32_t(uint8_t(text[0])) << 24) | (uint32_t(uint8_t(text[1])) << 16) | (uint32_t(uint8_t(text[2])) << 8) | uint8_t(text[3]);
}

std::string to_string(uint32_t code)
{
   std::string text(key_length, ' ');
   for (size_t i = 0; i < key_length; i++)
      text[i] = static_cast<char>(code >> (8 * (key_length - 1 - i)));
   return text;
}

host_result<uint32_t> to_code(const std::string& key)
{
   if (key.size() != key_length)
      return host_error{"SMC key", 0, "'" + key + "' is not four characters"};
   return four_cc({key[0], key[1], key[2], key[3], '\0'});
}

host_result<key_data> call(uint32_t connection, key_data input)
{
   key_data output{};
   size_t size = sizeof(output);
   const kern_return_t kr = IOConnectCallStructMethod(connection, handle_event_selector, &input, sizeof(input), &output, &size);
   if (kr != KERN_SUCCESS)
      return host_error{"IOConnectCallStructMethod", kr, "the SMC call failed"};
   if (output.result != 0)
      return host_error{"AppleSMC", output.result, "the SMC refused the request"};
   return output;
}

uint64_t big_endian(const uint8_t* bytes, size_t size)
{
   uint64_t value = 0;
   for (size_t i = 0; i < size; i++)
      value = (value << 8) | bytes[i];
   return value;
}

}

smc::smc(uint32_t connection) : m_connection(connection) {}

smc::~smc()
{
   IOServiceClose(m_connection);
}

host_result<std::unique_ptr<smc>> smc::open()
{
   io_service_t service = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching(smc_service));
   if (service == IO_OBJECT_NULL)
      return host_error{"IOServiceGetMatchingService", 0, std::string(smc_service) + " not found"};
   io_connect_t connection = IO_OBJECT_NULL;
   const kern_return_t kr = IOServiceOpen(service, mach_task_self(), 0, &connection);
   IOObjectRelease(service);
   if (kr != KERN_SUCCESS)
      return host_error{"IOServiceOpen", kr, std::string("cannot open ") + smc_service};
   return std::unique_ptr<smc>(new smc(connection));
}

host_result<uint32_t> smc::key_count()
{
   const auto value = read_number(key_count_key);
   if (const auto* e = std::get_if<host_error>(&value))
      return *e;
   return static_cast<uint32_t>(std::get<double>(value));
}

host_result<std::string> smc::key_at(uint32_t index)
{
   key_data request{};
   request.command = key_from_index_command;
   request.index = index;
   const auto reply = call(m_connection, request);
   if (const auto* e = std::get_if<host_error>(&reply))
      return *e;
   return to_string(std::get<key_data>(reply).key);
}

host_result<double> smc::read_number(const std::string& key)
{
   const auto code = to_code(key);
   if (const auto* e = std::get_if<host_error>(&code))
      return *e;

   key_data info_request{};
   info_request.key = std::get<uint32_t>(code);
   info_request.command = key_info_command;
   const auto info_reply = call(m_connection, info_request);
   if (const auto* e = std::get_if<host_error>(&info_reply))
      return host_error{"read SMC key " + key, e->code, e->message};
   const key_info info = std::get<key_data>(info_reply).info;

   key_data read_request{};
   read_request.key = info_request.key;
   read_request.info.data_size = info.data_size;
   read_request.command = read_key_command;
   const auto read_reply = call(m_connection, read_request);
   if (const auto* e = std::get_if<host_error>(&read_reply))
      return host_error{"read SMC key " + key, e->code, e->message};
   const auto& bytes = std::get<key_data>(read_reply).bytes;

   const std::string type = to_string(info.data_type);
   if (type == "flt " && info.data_size == sizeof(float)) {
      float value;
      std::memcpy(&value, bytes.data(), sizeof(value));
      return static_cast<double>(value);
   }
   if (type == "ui8 " || type == "ui16" || type == "ui32")
      return static_cast<double>(big_endian(bytes.data(), info.data_size));
   if (type == "sp78" && info.data_size == sizeof(int16_t)) {
      constexpr double fixed_point_scale = 256.0;
      return static_cast<int16_t>(big_endian(bytes.data(), info.data_size)) / fixed_point_scale;
   }
   return host_error{"read SMC key " + key, 0, "unsupported data type '" + type + "' of " + std::to_string(info.data_size) + " bytes"};
}

}
