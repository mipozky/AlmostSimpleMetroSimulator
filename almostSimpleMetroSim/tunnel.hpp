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
        bool isEnd = false;
        bool fwd = true;
    };
    struct TileRef { int sec; int idx; bool fwd; };

    deque<TunnelSprite> tunnels;
    RenderWindow* window;
    Texture tunnelTexture;
    mutex mutex;
    Map& map;
    unsigned seenSwitchVersion = 0;
public:
    tunnelSet(RenderWindow* window, Texture& tex, Map& m)
        : window(window), tunnelTexture(tex), map(m) {
    }
    bool endPlaced = false;
    bool startPlaced = false;

private:
    static float widthOf(const Sprite& s) { return s.getTextureRect().size.x * DRAW_SCALE; }

    float tileMeters(int sec) const {
        return map.sections[sec].tunnelTyp.mainSpr.getTextureRect().size.x/ (float)METER_TO_PX;
    }
    int tileCount(int sec) const {
        return (int)ceil(map.sections[sec].length / tileMeters(sec) - 1e-4f);
    }
    float tileWidthM(int sec, int idx) const {
        float tm = tileMeters(sec);
        return min(tm, map.sections[sec].length - idx * tm);
    }

    bool stepAhead(TileRef& t) const {
        const auto& s = map.sections[t.sec];
        int ni = t.idx + (t.fwd ? 1 : -1);
        if (ni >= 0 && ni < tileCount(t.sec)) { t.idx = ni; return true; }
        int node = t.fwd ? s.nodeB : s.nodeA;
        int next = map.nodes[node].nextSection(t.sec);
        if (next == -1) return false;
        t.sec = next;
        t.fwd = (map.sections[next].nodeA == node);
        t.idx = t.fwd ? 0 : tileCount(next) - 1;
        return true;
    }
    bool stepBehind(TileRef& t) const {
        const auto& s = map.sections[t.sec];
        int ni = t.idx - (t.fwd ? 1 : -1);
        if (ni >= 0 && ni < tileCount(t.sec)) { t.idx = ni; return true; }
        int node = t.fwd ? s.nodeA : s.nodeB;
        int prev = map.nodes[node].nextSection(t.sec);
        if (prev == -1) return false;
        t.sec = prev;
        t.fwd = (map.sections[prev].nodeB == node);
        t.idx = t.fwd ? tileCount(prev) - 1 : 0;
        return true;
    }

    TunnelSprite makeTile(const TileRef& t, bool end) {
        tunnelType& tt = map.sections[t.sec].tunnelTyp;
        TunnelSprite ts{ end ? tt.endSpr : tt.mainSpr, tt.textType, t.sec, t.idx, end, t.fwd };
        ts.sprite.setScale(Vector2f(DRAW_SCALE, DRAW_SCALE));
        if (!end) {
            IntRect r = ts.sprite.getTextureRect();
            r.size.x = min(r.size.x, (int)round(tileWidthM(t.sec, t.idx) * METER_TO_PX));
            ts.sprite.setTextureRect(r);
        }
        return ts;
    }

public:
    void moveTunnels(Vector2f offset) {
        for (auto& T : tunnels) T.sprite.move(offset);
    }
    void draw() {
        lock_guard<std::mutex> lock(mutex);
        for (const auto& T : tunnels) window->draw(T.sprite);
    }

    void sync(int sec, float progress, bool fwd, float headX) {
        lock_guard<std::mutex> lock(mutex);

        if (seenSwitchVersion != map.switchVersion) {
            seenSwitchVersion = map.switchVersion;
            tunnels.clear();
            endPlaced = startPlaced = false;
        }

        const float tm = tileMeters(sec);
        int idx = clamp((int)floor(progress / tm), 0, tileCount(sec) - 1);
        float lo = idx * tm, hi = lo + tileWidthM(sec, idx);
        float left = headX - (fwd ? (hi - progress) : (progress - lo)) * DRW_METER_TO_PX;

        for (auto& T : tunnels)
            if (!T.isEnd && T.sectionIndex == sec && T.spriteIndex == idx && T.fwd == fwd) {
                moveTunnels(Vector2f(left - T.sprite.getPosition().x, 0.f));
                generateTunnel();
                return;
            }

        tunnels.clear();
        endPlaced = startPlaced = false;
        auto ts = makeTile({ sec, idx, fwd }, false);
        ts.sprite.setPosition(Vector2f(left, window->getSize().y / 2.f));
        tunnels.push_back(move(ts));
        generateTunnel();
    }

    void generateTunnel() {
        if (tunnels.empty()) return;
        const float sw = window->getSize().x;
        const float y = window->getSize().y / 2.f;
        const float margin = 500.f;

        while (tunnels.size() > 1 && tunnels[tunnels.size() - 2].sprite.getPosition().x > sw + margin) {
            tunnels.pop_back();
            startPlaced = false;
        }
        while (tunnels.size() > 1 && tunnels[1].sprite.getPosition().x <= -margin) {
            if (tunnels.front().isEnd) endPlaced = false;
            tunnels.pop_front();
        }

        while (!endPlaced && tunnels.front().sprite.getPosition().x > -margin) {
            const auto& f = tunnels.front();
            TileRef t{ f.sectionIndex, f.spriteIndex, f.fwd };
            float fx = f.sprite.getPosition().x;
            bool end = !stepAhead(t);
            TunnelSprite ts = makeTile(t, end);
            ts.sprite.setPosition(Vector2f(fx - widthOf(ts.sprite), y));
            tunnels.push_front(move(ts));
            if (end) endPlaced = true;
        }

        while (!startPlaced && tunnels.back().sprite.getPosition().x < sw + margin) {
            const auto& b = tunnels.back();
            TileRef t{ b.sectionIndex, b.spriteIndex, b.fwd };
            float nx = b.sprite.getPosition().x + widthOf(b.sprite);
            if (!stepBehind(t)) { startPlaced = true; break; }
            TunnelSprite ts = makeTile(t, false);
            ts.sprite.setPosition(Vector2f(nx, y));
            tunnels.push_back(move(ts));
        }
    }
};