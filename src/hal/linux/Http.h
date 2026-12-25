// The little of HTTP that WebMk3 and WebFiles share.
#pragma once
#include <string>

namespace monad {

// Of the first header with this name, empty without one. request: the head, up to the empty line.
std::string HeaderOf(const std::string& request, const char* name);
// A whole answer that ends the connection.
std::string PlainAnswer(const char* status, const std::string& body, const char* type = "text/plain; charset=utf-8");
void AppendJsonEscaped(std::string& out, const char* text);

}  // namespace monad
