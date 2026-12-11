#pragma once

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace pixelgame::backend
{
nlohmann::json Register(const std::string& username, const std::string& password);
nlohmann::json Login(const std::string& username, const std::string& password);
nlohmann::json LoadSave(const std::string& token);
void StoreSave(const std::string& token, const nlohmann::json& saveData);
nlohmann::json LoadGameBalance(const std::string& token);
void StoreGameBalance(const std::string& token,
                      const nlohmann::json& gameBalance);
std::vector<unsigned char> DownloadPng(const std::string& url);
} // namespace pixelgame::backend
