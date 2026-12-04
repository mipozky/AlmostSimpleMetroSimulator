// 438 772
#pragma once
#include <SFML/Audio.hpp>
#include <SFML/Graphics.hpp>
#include <mutex>
#include <deque>
#include "map.hpp"
using namespace sf;
using namespace std;

class tunnelSet {
	struct TunnelSprite {
		Sprite sprite;
		string textureType;
		int sectionIndex;
		int spriteIndex;
	};
    std::deque<TunnelSprite> tunnels;
    RenderWindow* window;
    Texture tunnelTexture;
    bool generatedFirst = false;
    mutex mutex;
    Map& map;
	int zeroPos = 0;
	int currentOffset = 0;
public:
    tunnelSet(RenderWindow* window, Texture& tex, Map& m)
        : window(window), tunnelTexture(tex), map(m) {
    }
	int currentSection = 0;
	float sectionProgress = 0.f;
	bool endPlaced = false;
    void generateTunnel() {
        const float sw = window->getSize().x;
        const float y = window->getSize().y / 2.f;
        const float margin = 500.f;

        while (!tunnels.empty() &&
            tunnels.back().sprite.getPosition().x > sw + margin)
            tunnels.pop_back();

        if (tunnels.empty()) {
            endPlaced = false;
            tunnelType& tt = map.sections[currentSection].tunnelTyp;
            float w = tt.mainSpr.getTextureRect().size.x * DRAW_SCALE;

            TunnelSprite first{ tt.mainSpr, tt.textType, currentSection, 0 };
            first.sprite.setPosition(Vector2f(0.f, y));
            tunnels.push_back(std::move(first));
            first.sprite.setScale(Vector2f(DRAW_SCALE, DRAW_SCALE));

            for (int i = 1; tunnels.back().sprite.getPosition().x < sw + margin; ++i) {
                TunnelSprite b{ tt.mainSpr, tt.textType, currentSection, -i };
                b.sprite.setScale(Vector2f(DRAW_SCALE, DRAW_SCALE));
                b.sprite.setPosition(Vector2f(tunnels.back().sprite.getPosition().x + w, y));
                tunnels.push_back(std::move(b));
            }
        }
        
        while (!endPlaced && tunnels.front().sprite.getPosition().x > -margin) {
            int secIdx = tunnels.front().sectionIndex;
            int sprIdx = tunnels.front().spriteIndex + 1;

            Map::Section& sec = map.sections[secIdx];
            float tileMeters = sec.tunnelTyp.mainSpr.getTextureRect().size.x * DRAW_SCALE / METER_TO_PX;
            int count = (int)ceil(sec.length / tileMeters);

            bool end = false;
            if (sprIdx >= count) {
                int next = map.nodes[sec.nodeB].nextSection(secIdx);
                if (next == -1) end = true;
                else { secIdx = next; sprIdx = 0; }
            }

            tunnelType& tt = map.sections[secIdx].tunnelTyp;
            const Sprite& spr = end ? tt.endSpr : tt.mainSpr;
            float w = spr.getTextureRect().size.x * DRAW_SCALE;
            float x = tunnels.front().sprite.getPosition().x - w;

            TunnelSprite ts{ spr, tt.textType, secIdx, sprIdx };
            ts.sprite.setPosition(Vector2f(x, y));
			ts.sprite.setScale(Vector2f(DRAW_SCALE, DRAW_SCALE));
            tunnels.push_front(std::move(ts));
            if (end) endPlaced = true;
        }
    }
    void moveTunnels(Vector2f offset) {

        for (auto& T : tunnels) {
            T.sprite.move(offset);
        }
    }
    void simulate(float offset) {
        lock_guard<std::mutex> lock(mutex);
        moveTunnels(Vector2f(offset, 0.f));
        generateTunnel();
    }
    void draw() {
        std::lock_guard<std::mutex> lock(mutex);
        for (const auto& T : tunnels) {
            try {
                window->draw(T.sprite);
            }
            catch
            (const exception& e) {
                throw runtime_error(string("Error drawing tunnels: ") + e.what());
            }
        }
    }

};
