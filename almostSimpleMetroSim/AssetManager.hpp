#pragma once
#include <unordered_map>
#include <string>
#include <iostream>

using namespace std;

#include <SFML/Audio.hpp>
#include <variant>
#include <string>
#include <unordered_map>
#include <memory>
#include <type_traits>
#include <fstream>
#include <filesystem>

class AssetManager {
    using loadFileType = std::variant<sf::Texture, sf::SoundBuffer>;
    using openFileType = std::variant<sf::Font, std::unique_ptr<sf::Music>>;

    class loadFileAssetManager {
    public:
        template <typename T>
        T& get(const std::string& path) {
            auto it = assets.find(path);
            if (it == assets.end()) {
                T asset;
                if (!asset.loadFromFile(path))
                    throw std::runtime_error("Load failed: " + path);

                it = assets.emplace(path, std::move(asset)).first;
            }
            return std::get<T>(it->second);
        }
        void forget(const std::string& path) { assets.erase(path); }
    private:
        std::unordered_map<std::string, loadFileType> assets;
    };

    class openFileAssetManager {
    public:
        template <typename T>
        T& get(const std::string& path) {
            auto it = assets.find(path);
            if (it == assets.end()) {
                if constexpr (is_same_v<T, sf::Music>) {
                    auto music = std::make_unique<sf::Music>();
                    if (!music->openFromFile(path))
                        throw std::runtime_error("Open failed: " + path);
                    it = assets.emplace(path, std::move(music)).first;
                }
                else {
                    T asset;
                    if (!asset.openFromFile(path))
                        throw std::runtime_error("Open failed: " + path);
                    it = assets.emplace(path, std::move(asset)).first;
                }
            }

            if constexpr (std::is_same_v<T, sf::Music>) {
                return *std::get<std::unique_ptr<sf::Music>>(it->second);
            }
            else {
                return std::get<T>(it->second);
            }
        }
        void forget(const std::string& path) { assets.erase(path); }
    private:
        std::unordered_map<std::string, openFileType> assets;
    };

    loadFileAssetManager loadFileManager;
    openFileAssetManager openFileManager;
    vector<string> registeredLocations;

	string findExistingPath(string& path) {
        for (const auto& location : registeredLocations) {
            if (filesystem::exists(location + path)) {
                path = location + path;
                return path;
            }
        }
		return "*" + path;
    }
    template <typename T>
    string getSubfolder() {
        if constexpr (is_same_v<T, sf::Font>) return "fonts\\";
        else if constexpr (is_same_v<T, sf::Music> or is_same_v<T, sf::SoundBuffer>) return "sounds\\";
        else return "textures\\";
    }

public:
    void registerLocation(const string& location) {
		registeredLocations.push_back(location);
	}
    AssetManager() {
		registerLocation("assets\\");
	}
    template <typename T>
    T& get(const std::string& path) {
        string fullPath = getSubfolder<T>() + path;
        if constexpr (std::is_same_v<T, sf::Font> || std::is_same_v<T, sf::Music>) {
            return openFileManager.get<T>(findExistingPath(fullPath));
        }
        else {
            return loadFileManager.get<T>(findExistingPath(fullPath));
        }
    }
};