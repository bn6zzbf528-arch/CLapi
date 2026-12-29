#pragma once
#include <cstdio>
static int failures = 0;
#define CHECK(c, what) do { if (!(c)) { ++failures; std::printf("FEHLER Zeile %d: %s\n", __LINE__, what); } else std::printf("ok  %s\n", what); } while (0)
#define DONE() (std::printf(failures ? "%d Fehler\n" : "Alles in Ordnung\n", failures), failures ? 1 : 0)
