#ifndef NOVA_LOGGING_H
#define NOVA_LOGGING_H
#pragma once

// Logging of novasvg is libstb's: nova::logging is stb::logging under another name (a namespace alias), so a
// logger, a level and a handler are the same types. novasvg writes to loggers named "novasvg" and "novasvg.svg",
// "novasvg.pdf" and "novasvg.font" below it:
//
//   nova::logging::get_logger("novasvg").set_level(nova::logging::level::debug);
//   nova::logging::get_logger("novasvg").add_handler(nova::logging::file_handler("nova.log"));

#include <stb/logging.hpp>

namespace nova {

namespace logging = stb::logging;

}  // namespace nova

#endif  // NOVA_LOGGING_H
