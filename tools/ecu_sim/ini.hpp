// tools/ecu_sim/ini.hpp —— tiny INI parser (sections + key=value).
#pragma once

#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace ecu_sim {

struct IniFile {
    // section -> (key -> value); order preserved via sections_order.
    std::map<std::string, std::map<std::string, std::string>> sections;
    std::vector<std::string> sections_order;

    bool load(const std::string& path) {
        FILE* fp = std::fopen(path.c_str(), "rb");
        if (!fp) return false;
        std::string cur;
        char buf[1024];
        while (std::fgets(buf, sizeof(buf), fp)) {
            std::string line = buf;
            // strip
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r' ||
                                      line.back() == ' ' || line.back() == '\t'))
                line.pop_back();
            std::size_t i = 0;
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
            if (i == line.size() || line[i] == '#' || line[i] == ';') continue;
            if (line[i] == '[') {
                auto e = line.find(']', i);
                if (e == std::string::npos) continue;
                cur = line.substr(i + 1, e - i - 1);
                if (sections.find(cur) == sections.end()) sections_order.push_back(cur);
                sections[cur];
                continue;
            }
            auto eq = line.find('=', i);
            if (eq == std::string::npos) continue;
            std::string k = line.substr(i, eq - i);
            std::string v = line.substr(eq + 1);
            while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
            std::size_t vs = 0;
            while (vs < v.size() && (v[vs] == ' ' || v[vs] == '\t')) ++vs;
            sections[cur][k] = v.substr(vs);
        }
        std::fclose(fp);
        return true;
    }
};

} // namespace ecu_sim
