#pragma once
// Wspólne nagłówki rdzenia silnika: logowanie, pliki, ścieżki zasobów.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

using glm::vec2;
using glm::vec3;
using glm::vec4;
using glm::mat4;
using glm::ivec2;

namespace core {

void log(const char* fmt, ...);
[[noreturn]] void fatal(const char* fmt, ...);

/** katalog zasobów (assets/) wyszukany względem pliku wykonywalnego lub bieżącego katalogu */
const std::string& userDir();   // zapisy, ustawienia i dziennik: ~/.config/operator albo %APPDATA%\Operator
void startLog();                // Windows bez konsoli: dziennik do userDir()/log.txt
bool restart(const std::vector<std::string>& args);   // uruchamia program od nowa z podanymi opcjami
const std::string& assetsDir();
std::string asset(const std::string& rel);

bool readFile(const std::string& path, std::string& out);
bool readBinary(const std::string& path, std::vector<uint8_t>& out);
bool fileExists(const std::string& path);

double now();  // sekundy od startu

}  // namespace core

#define LOG(...) core::log(__VA_ARGS__)
