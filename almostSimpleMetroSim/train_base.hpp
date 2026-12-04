




#pragma once
#include <SFML/Audio.hpp>
#include <SFML/Graphics.hpp>
#include <functional>
#include <vector>
#include <array>
#include <string>
#include <unordered_map>

#include "mevent.hpp"
#include "MGraphics.hpp"
#include "map.hpp"

using namespace std;
using namespace sf;

struct animDrive {
    enum class EaseType { Linear, EaseIn, EaseOut, EaseInOut, Custom };

    animDrive() = default;
    animDrive(float start, float end, float dur,
        EaseType ease = EaseType::Linear,
        bool revEase = false, bool looped = false)
        : RelstartPos(start), RelendPos(end), RelcurPos(start),
        duration(dur), loop(looped), ease(ease), revEase(revEase) {
    }

    EaseType ease = EaseType::Linear;
    float RelstartPos = 0, RelendPos = 0, RelcurPos = 0;
    float duration = 0, elapsed = 0;
    bool  finished = false, backFinished = true, loop = false, revEase = false;
    float(*customEase)(float) = nullptr;

    float applyEase(float t) {
        EaseType e = ease;
        if (e == EaseType::EaseIn && revEase) e = EaseType::EaseOut;
        else if (e == EaseType::EaseOut && revEase) e = EaseType::EaseIn;
        switch (e) {
        case EaseType::Linear:    return t;
        case EaseType::EaseIn:    return t * t;
        case EaseType::EaseOut:   return t * (2 - t);
        case EaseType::EaseInOut: return t < 0.5f ? 2 * t * t : 1 - pow(-2 * t + 2, 2) / 2;
        case EaseType::Custom:    return customEase(t);
        default:                  return t;
        }
    }
    void stepForward(float dt) {
        if (finished) return;
        backFinished = false;
        elapsed += dt;
        if (duration <= 0 || elapsed >= duration) { RelcurPos = RelendPos; finished = true; return; }
        RelcurPos = RelstartPos + (RelendPos - RelstartPos) * applyEase(elapsed / duration);
    }
    void stepBackward(float dt) {
        if (backFinished) return;
        finished = false;
        elapsed -= dt;
        if (duration <= 0 || elapsed <= 0.f) { elapsed = 0; RelcurPos = RelstartPos; backFinished = true; return; }
        bool wasRev = revEase; revEase = !revEase;
        RelcurPos = RelstartPos + (RelendPos - RelstartPos) * applyEase(elapsed / duration);
        revEase = wasRev;
    }
};

struct fSprite {
    Sprite    sprite;
    Vector2f  relPos;
    animDrive anim;

    explicit fSprite(const Sprite& spr) : sprite(spr), relPos(spr.getPosition()) {}
    explicit fSprite() : sprite(mg::emptyTex), relPos(0.f, 0.f), anim() {}

    void setSprite(const Sprite& spr) {
        sprite = spr;
        relPos = spr.getPosition();
    }

	void setPosition(Vector2f pos) {
		sprite.setPosition(pos + relPos);
	}

    Vector2f getPosition() {
        return sprite.getPosition() - relPos;
    }

    void updateAnim(float dt, bool forward = true) {
        if (forward) anim.stepForward(dt);
        else         anim.stepBackward(dt);
        relPos.x = anim.RelcurPos;
    }
    void Hide() {
        sprite.setColor(Color(255, 255, 255, 0));
    }
    void Show() {
        sprite.setColor(Color(255, 255, 255, 255));
    }
    void ToggleVisible() {
        if (sprite.getColor() == Color(255, 255, 255, 0)) Show();
        else Hide();
    }
    void SetVisible(bool visible) { if (visible) Show(); else Hide(); }
};
struct KeyListener {
    vector<pair<sf::Keyboard::Key, function<void()>>> PressBindings;
    vector<pair<sf::Keyboard::Key, function<void()>>> ReleaseBindings;
    void bind(sf::Keyboard::Key key, function<void()> fn, bool onPress = true) {
        if (onPress) {
            PressBindings.push_back({key, move(fn)});
        }
        else {
            ReleaseBindings.push_back({key, move(fn)});
        }
    }

    void process(const vector<MEvent>& input) const {
        for (const auto& m : input) {
            if (m.type == "KeyPressed") {
                auto it = find_if(PressBindings.begin(), PressBindings.end(), [&m](const auto& binding) {
                    return binding.first == m.key;
                });
                if (it != PressBindings.end()) it->second();
            }
            else if (m.type == "KeyReleased") {
                auto it = find_if(ReleaseBindings.begin(), ReleaseBindings.end(), [&m](const auto& binding) {
                    return binding.first == m.key;
                });
                if (it != ReleaseBindings.end()) it->second();
            }
        }
    }
};
struct Driver {
    Driver(AssetManager& tm) {
        keyListener.bind(Keyboard::Key::A, [this]() {if(state!=Seated) state = WalkingLeft;});
        keyListener.bind(Keyboard::Key::A, [this]() {if(state!=Seated) state = Standing;}, false);
        keyListener.bind(Keyboard::Key::D, [this]() {if(state!=Seated) state = WalkingRight;});
        keyListener.bind(Keyboard::Key::D, [this]() {if(state!=Seated) state = Standing;}, false);

		seated.setSprite(Sprite(tm.get<Texture>("textures\\driverSkins\\driver_1_siting.png")));
		standing.setSprite(Sprite(tm.get<Texture>("textures\\driverSkins\\driver_1_standing.png")));
		walking.setSprite(Sprite(tm.get<Texture>("textures\\driverSkins\\driver_1_walking.png")));
		seated.sprite.setOrigin(Vector2f(11, 41));
        standing.sprite.setOrigin(Vector2f(standing.sprite.getTexture().getSize().x / 2, standing.sprite.getTexture().getSize().y));
		walking.sprite.setOrigin(Vector2f(walking.sprite.getTexture().getSize().x / 2, walking.sprite.getTexture().getSize().y));
		seated.sprite.setScale(Vector2f(DRAW_SCALE, DRAW_SCALE));
        standing.sprite.setScale(Vector2f(DRAW_SCALE, DRAW_SCALE));
        walking.sprite.setScale(Vector2f(DRAW_SCALE, DRAW_SCALE));

    }
	void simulate(const std::vector<MEvent>& input, float dt) {
		keyListener.process(input);
        if (state == WalkingLeft) {
            localPos -= 1.3 * dt * METER_TO_PX;
			walking.sprite.setScale(Vector2f(DRAW_SCALE, DRAW_SCALE));
            standing.sprite.setScale(Vector2f(DRAW_SCALE, DRAW_SCALE));
        }
        if (state == WalkingRight) {
            localPos += 1.3 * dt * METER_TO_PX;
			walking.sprite.setScale(Vector2f(-DRAW_SCALE, DRAW_SCALE));
            standing.sprite.setScale(Vector2f(-DRAW_SCALE, DRAW_SCALE));
        }
	}
    void draw(RenderWindow* window) {
        switch (state) {
        case Seated: window->draw(seated.sprite); break;
        case Standing: window->draw(standing.sprite); break;
        case WalkingLeft: case WalkingRight: window->draw(walking.sprite); break;
        }
    }
	void setSeatPosition(Vector2f pos) {
		seatPos = pos;
	}
    void updatePos() {
        Vector2f p = carPos + Vector2f(localPos * DRAW_SCALE, floorHeight * DRAW_SCALE);
        standing.sprite.setPosition(p);
        walking.sprite.setPosition(p);
		seated.sprite.setPosition(seatPos * DRAW_SCALE + carPos);
    }
	Vector2f carPos;
	Vector2f seatPos;
	int floorHeight = 0;
	void sit() { state = Seated; }
	KeyListener keyListener;
	enum State { Seated, Standing, WalkingLeft, WalkingRight } state = Seated;
    float localPos = 0.0f;
    fSprite seated;
    fSprite standing;
    fSprite walking;
	bool running = 0;

};

class Ent_Train
{
protected:
    class UI {
    public:
        vector<mg::Button>  buttons;
        vector<mg::TickBox> switches;
        vector<mg::Lever>   levers;
        vector<mg::Gauge>   gauges;
        vector<Sprite>      uiSprites;

        void addButton(Vector2f size, Vector2f pos, Color color,
            const Font& font, string text,
            RenderWindow* window, function<void()> cb)
        {
            buttons.emplace_back(size, pos, color, font, text, window, cb);
        }
        void addLever(Vector2f pos, Vector2f handleColsize, Vector2f handleColpos, Color color, const Font& font, string text,
            RenderWindow* window, const Texture& handleSpr, Vector2f handleSpriteOffset,
            const Texture& baseSpr, Vector2f baseSpriteOffset, Vector2f hingeloc, float startAngle_,
            float moveAngle, int positions, function<void()> cb)
        {
            levers.emplace_back(Vector2f(0, 0), pos, handleColsize, handleColpos, color,
                text, window,
                handleSpr, handleSpriteOffset,
                baseSpr, baseSpriteOffset,
                hingeloc, startAngle_, moveAngle, positions, false, cb);
        }
        void addGauge(Vector2f size, Vector2f pos, RenderWindow* window,
            const Texture& base, const Texture& needleTex, Vector2f spriteOffset, Vector2f hinge,
            float minVal, float maxVal,
            float minAngle, float maxAngle,
            float physLimitDegrees,
            bool circular = false)
        {
            gauges.emplace_back(size, pos, window,
                base, needleTex, spriteOffset, hinge,
                minVal, maxVal, minAngle, maxAngle,
                physLimitDegrees, circular);
        }
        void addSwitch(Vector2f size, Vector2f pos, const Font& font,
            string text, RenderWindow* window, function<void()> cb,
            Texture& boxTex, Texture& checkTex, Texture& negTex)
        {
            switches.emplace_back(size, pos, font, text, window, cb,
                boxTex, checkTex, negTex);
        }
        void adduiSprite(const Sprite& spr) { uiSprites.push_back(spr); }

        void checkEvents(const Event& ev) {
            for (auto& b : buttons)  b.checkPress(ev);
            for (auto& s : switches) s.checkPress(ev);
            for (auto& l : levers)   l.CheckMovement(ev);
        }
        void draw(RenderWindow* window) {
            // quickLog("started to draw");
            for (auto& l : levers)    l.draw();
            for (auto& spr : uiSprites) window->draw(spr);
            // quickLog("drawn sprites");
            for (auto& b : buttons)   b.draw();
            // quickLog("drawn buttons");
            for (auto& s : switches)  s.draw();
            // quickLog("drawn switches");
            // quickLog("drawn levers");
            for (auto& g : gauges)    g.draw();
            // quickLog("drawn gauges");
        }
    };
    KeyListener keyListener;

    struct wireBus {

        array<float, 32> local{};
        array<float, 32> train{};

        vector <pair<int, int>> swaps{};
        bool swapON = false;
        void addSwap(int v1, int v2) {
            swaps.push_back(pair<int, int>{v1, v2});
        }
        void writeWire(int idx, int val) {
            if (swapON) {
                for (auto& pair : swaps) {
                    if (idx == pair.first) {
                        idx = pair.second;
                        break;
                    }
                    else if (idx == pair.second) {
                        idx = pair.first;
                        break;
                    }
                }
            }
            train[idx] += (val - local[idx]);
            local[idx] = val;
        }
        inline int readWire(int idx) {
            if (swapON) {
                for (auto& pair : swaps) {
                    if (idx == pair.first) { 
                        idx = pair.second;
                        break;
                    }
                    else if (idx == pair.second) {
                        idx = pair.first;
                        break;
                    }
                }
            }
            return train[idx];
        }
    };

    Vector2f scale;
    Vector2f pos{};
    int entityId;
    RenderWindow* window;
    wireBus wireBus;

    const float g = 9.81;
    float defMass = 1000;
	float floorHeight = 0;
    int PassCount = 0;

    virtual vector<MEvent> simulate(vector<MEvent>* input, float dt) {
        if (activeDriver) {
			activeDriver->updatePos();
            keyListener.process(*input);
			if (activeDriver->localPos > carIntStart + carIntLength) activeDriver->localPos = carIntStart + carIntLength;
            if (activeDriver->localPos < carIntStart) activeDriver->localPos = carIntStart;
        }

        mass = defMass + PassCount * 70;

        auto& spl = spriteList;
        //spl.updatePositions(pos + Vector2f(activeDriver ? activeDriver->state != Driver::State::Seated ? activeDriver->localPos * DRAW_SCALE : 0 : 0, 0));

        return {};
    }

    bool ids() {
        return activeDriver && activeDriver->state == Driver::Seated;
    }

    float movedDistance = 0.0f;
    bool distanceTaken = false;

    struct button {
        bool value() {
            taken = true;
            return val;
        };
        bool taken = false;
        bool val = false;
        void process() {
            if (taken) val = false;
        }
    };
    
public:
    void drawLow() {
        for (auto& s : spriteList.bottomSprites) {
            window->draw(s.sprite);
        }
    }
    void drawHigh() {
        for (auto& s : spriteList.topSprites) {
            window->draw(s.sprite);
        }
    }
    int mmlength = 20000;
    ALSFreq alsFreq = 0;
    int signSpeedLimit = 0;
    virtual ~Ent_Train() {
    //    std::ofstream file("force" + std::to_string(entityId) + ".txt", std::ios::app);

    //        if (file.is_open()) {
    //            string sum = "";
				//for (const auto& force : forceHistory) {
				//	sum += std::to_string(force) + "\n";
				//}
				//file << sum;
				//file.close();
    //        }
    };
    float main750v = 0;
    UI ui;
    struct SpriteList {
        vector<fSprite> topSprites;
        vector<fSprite> bottomSprites;

        void addTop(const Sprite& spr) { topSprites.emplace_back(spr); }
        void addBottom(const Sprite& spr) { bottomSprites.emplace_back(spr); }
        void addTop(const Sprite& spr, animDrive anim) {
            topSprites.emplace_back(spr);
            topSprites.back().anim = anim;
        }
        void addBottom(const Sprite& spr, animDrive anim) {
            bottomSprites.emplace_back(spr);
            bottomSprites.back().anim = anim;
        }

        void updatePositions(Vector2f wagPos) {
            for (auto& s : topSprites)
                s.sprite.setPosition(s.relPos + wagPos);
            for (auto& s : bottomSprites)
                s.sprite.setPosition(s.relPos + wagPos);
        }
        void applyScale(Vector2f sc) {
            for (auto& s : topSprites)
                s.sprite.setScale(sc);
            for (auto& s : bottomSprites)
                s.sprite.setScale(sc);
        }
    };
    SpriteList spriteList;
    float speed = 0.f;
    float accel = 0.f;
    int wagonCount = 1;

    float takeMovedDistance() { distanceTaken = !distanceTaken; return movedDistance; }
    bool isHead = false;
    vector<MEvent> events;
	shared_ptr<Driver> activeDriver;
	void addDriver(shared_ptr<Driver> driver) {
		activeDriver = driver;
		activeDriver->carPos = pos;
		activeDriver->floorHeight = floorHeight;
		activeDriver->setSeatPosition(Vector2f(driverSeatPos, driverSeatHeight));
		isHead = true;
	}
	void removeDriver() {
		activeDriver = nullptr;
		isHead = false;
	}
    Ent_Train(int id, RenderWindow* window, AssetManager& tm, int floorHeight, int driverSeatPos, int driverSeatHeight,int intStart, int intLen, bool ishead = false, bool reversed = false) {
        entityId = id;
        wireBus.swapON = reversed;
        this->reversed = reversed;
        this->isHead = ishead;
        this->window = window;
		this->floorHeight = floorHeight;
		this->driverSeatPos = driverSeatPos;
		this->driverSeatHeight = driverSeatHeight;
		carIntStart = intStart;
		carIntLength = intLen;
		keyListener.bind(sf::Keyboard::Key::P, [this]() { driverToggleSitting(); });
    }

    Sprite& getSprite(int id) { return spriteList.bottomSprites[id].sprite; }

    array<float, 32> sendWires() { return wireBus.local; }
    void            setWires(array<float, 32> wires) { wireBus.train = wires; }

    float texPxPerM = 37.87f;
    void setScale(float coef = 1) {
        scale.x = scale.y = (METER_TO_PX / texPxPerM) * coef;
        for (auto& s : spriteList.topSprites) s.sprite.setScale(scale);
        for (auto& s : spriteList.bottomSprites) s.sprite.setScale(scale);
    }

    void updatePos() {
		if (activeDriver) activeDriver->updatePos();
        for (auto& s : spriteList.topSprites) s.sprite.setPosition(s.relPos + pos);
        for (auto& s : spriteList.bottomSprites) s.sprite.setPosition(s.relPos + pos);
    }

    void setPos(Vector2f newPos) {
        pos = newPos;
        if (activeDriver) activeDriver->carPos = pos;
        updatePos();
    }
	Vector2f getPos() { return pos; }

    vector<MEvent> getSentMev() { return events; }

    void sim(vector<MEvent>* input, float dt) {

        vector<MEvent> res = simulate(input, dt);
        events.assign(res.begin(), res.end());
    }

    void checkPreses(const Event& ev) {
        if (!isHead) return;
        ui.checkEvents(ev);
    }
    void drawui() {
        if (!isHead) return;
        if (activeDriver->state != Driver::State::Seated) return;
        ui.draw(window);
    }
	//float w1t1pos = 0.0f, w2t1pos = 0.0f, w1t2pos = 0.0f, w2t2pos = 0.0f;
    double TrainLine = 0;
    double BrakeLine = 0;
    bool TrainLineOpen = 0;
	bool brakeValveFront = 0, brakeValveRear = 0;
	bool trainValveFront = 0, trainValveRear = 0;
	bool reversed = false;
	int wagonId = 0;
	double netForce = 0.0;
	double mass = 1.0;
    int capacity = 0;
    void driverToggleSitting() {
		if (!activeDriver) return;
		if (activeDriver->state != Driver::State::Seated) {
			if (abs(driverSeatPos - activeDriver->localPos) < 1 * METER_TO_PX) {
                activeDriver->state = Driver::State::Seated;
            }
		}
        else {
			activeDriver->localPos = driverSeatPos;
            activeDriver->state = Driver::State::Standing;
        }
    }
    int carIntStart = 0.0f;
	int carIntLength = 0.0f;
protected:
    int driverSeatPos = 0.0f;
    int driverSeatHeight = 0.0f;

    struct relay {
        bool   normallyClosed = false;
        bool   pneumatic = false;
        bool   hasChangeTime = false;
        bool value = 0;
        double closeTime = 0.050;
        double openTime = 0.050;
        double Time = 0.0;
        double ChangeTime = 0.0;
        double Value = 0.0;
        double TargetValue = 0.0; 
        double Blocked = 0.0;

        relay(bool normallyClosed = false)
            : normallyClosed(normallyClosed)
        {
            Value = TargetValue = normallyClosed ? 1.0 : 0.0;
        }
        void sim(double dt) {
            Time += dt;
            if (hasChangeTime && Time > ChangeTime) {
                Value = TargetValue;
                hasChangeTime = false;
            }
            if (Value > 0.5) value = 1;
            else value = 0;
        }
        void close(double linePressure = -1.0) {
            if (Blocked > 0.0) return;
            if (Value == 1.0 && TargetValue == 1.0) return;
            if (pneumatic && linePressure < 3.0) return;

            if (!hasChangeTime || TargetValue != 1.0) {
                ChangeTime = Time + closeTime;
                hasChangeTime = true;
            }
            if (Value == 1.0) hasChangeTime = false;

            TargetValue = 1.0;
        }
        void open() {
            if (Blocked > 0.0) return;
            if (Value == 0.0 && TargetValue == 0.0) return;

            if (!hasChangeTime || TargetValue != 0.0) {
                ChangeTime = Time + openTime;
                hasChangeTime = true;
            }
            if (Value == 0.0) hasChangeTime = false;

            TargetValue = 0.0;
        }
        void set(bool v, double linePressure = -1.0) {
            if (v) close(linePressure);
            else   open();
        }
    };
    struct LevelRelay : relay {
        double triggerLevel = 0.0;

        explicit LevelRelay(double level = 0.0, bool normallyClosed = false)
            : relay(normallyClosed), triggerLevel(level) {
        }
        void set(double magnitude) {
            relay::set(fabs(magnitude) > triggerLevel);
        }
    };
};