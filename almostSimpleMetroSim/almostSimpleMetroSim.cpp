#include <SFML/Audio.hpp>
#include <SFML/Graphics.hpp>
#include <thread>
#include <memory>
#include <mutex>
#include <atomic>
#include <chrono>
#include <optional>
#include <vector>
#include <string>
#include <TGui/TGui.hpp>
#include <TGui/Backend/SFML-Graphics.hpp>
#include "console.hpp"
#include "includes.h"
#include "AssetManager.hpp"
#include "MGraphics.hpp"
#include "mevent.hpp"
#include "tunnel.hpp"
#include "train_base.hpp"
#include "703_E.hpp"
#include "map.hpp"
bool showfps = false;
bool simQuality = false;
#include <SFML/OpenGL.hpp>
#include <consoleapi3.h>
#include <windows.h>

using namespace std;
using namespace sf;

//#define KOSTIL

float simSpeed = 1.f;

void failureDraw(Console& console, tgui::Gui& gui, RenderWindow* window) {
    window->setActive(true);
    console.log("Fail draw enabled");
    HWND hwnd = window->getNativeHandle();
    while (window->isOpen()) {
        console.on();
        if (GetAsyncKeyState(VK_LWIN) & 0x8000 || GetAsyncKeyState(VK_RWIN) & 0x8000)
            ShowWindow(hwnd, SW_MINIMIZE);
        while (const auto event = window->pollEvent()) {
            gui.handleEvent(*event);
            if (event->is<sf::Event::Closed>()) window->close();
        }
        window->clear({ 20, 0, 0 });
        console.addBuffer();
        gui.draw();
        window->display();
    }
}
class MEventBus {
public:
    void emit(const MEvent& event) {
        lock_guard<mutex> lock(mutex_);
        eventLog.push_back(event);
    }
    void drainTo(vector<MEvent>& out) {
        lock_guard<mutex> lock(mutex_);
        if (eventLog.empty()) return;
        out.insert(out.end(), eventLog.begin(), eventLog.end());
        eventLog.clear();
    }
private:
    mutex mutex_;
    vector<MEvent> eventLog;
};

Ent_Train& findActiveHead(vector<unique_ptr<Ent_Train>>& cars) {
    for (auto& t : cars) {
        if (t->isHead == true) return *t;
    }
    return *cars[0];
}

struct Consist {
    vector<unique_ptr<Ent_Train>> cars;

    void updateWires() {
        array<float, 32> total{};
        for (auto& t : cars) {
            auto wires = t->sendWires();
            for (int i = 0; i < 32; i++)
                total[i] += wires[i];
        }
        for (auto& t : cars) {
            for (int i = 0; i < 32; i++)
                t->setWires(total);
        }
    }
    void writeWagonCount() {
        int count = cars.size();
        for (size_t i = 0; i < cars.size(); ++i) {
            cars[i]->wagonCount = count;
            cars[i]->wagonId = i;
        }
    }
 
    double equalizeCoupledPressure(float dT, double& selfP, double* otherP,
        bool valveOpen, float rate, float closeRate)
    {
        if (!valveOpen) return 0.0;

        double P2 = otherP ? *otherP : 0.0;
        if (!otherP) rate = (closeRate > 0.f) ? closeRate : rate;

        double dPdT = rate * (P2 - selfP);
        double dP = dPdT * dT;
        double P0 = (P2 + selfP) / 2.0;

        if (dP > 0) {
            selfP = min(P0, selfP + dP);
            if (otherP) *otherP = max(P0, *otherP - dP);
        }
        else {
            selfP = max(P0, selfP + dP);
            if (otherP) *otherP = min(P0, *otherP - dP);
        }
        return dP;
    }

    void getCoupledNeighbors(size_t i, Ent_Train** outFront, Ent_Train** outRear) {
        Ent_Train* self = cars[i].get();
        Ent_Train* towardsHead = (i > 0) ? cars[i - 1].get() : nullptr;
        Ent_Train* towardsTail = (i + 1 < cars.size()) ? cars[i + 1].get() : nullptr;

        if (self->reversed) {
            *outFront = towardsTail;
            *outRear = towardsHead;
        }
        else {
            *outFront = towardsHead;
            *outRear = towardsTail;
        }
    }

    void equalizeTrainLinePressure(float dT) {
        const float rate = 100.f;
        const float closeRate = 0.08f;

        for (size_t i = 0; i < cars.size(); i++) {
            Ent_Train* self = cars[i].get();
            Ent_Train* front;
            Ent_Train* rear;
            getCoupledNeighbors(i, &front, &rear);

            bool frontOpen = self->trainValveFront && front != nullptr;
            bool rearOpen = self->trainValveRear && rear != nullptr;

            double frontP = frontOpen ? front->TrainLine : 0.0;
            double rearP = rearOpen ? rear->TrainLine : 0.0;

            equalizeCoupledPressure(dT, self->TrainLine,
                frontOpen ? &frontP : nullptr, self->trainValveFront, rate, closeRate);
            if (frontOpen) front->TrainLine = frontP;

            equalizeCoupledPressure(dT, self->TrainLine,
                rearOpen ? &rearP : nullptr, self->trainValveRear, rate, closeRate);
            if (rearOpen) rear->TrainLine = rearP;

            self->TrainLineOpen = !frontOpen || !rearOpen;
        }
    }

    void equalizeBrakeLinePressure(float dT) {
        const float rate = 100.f;
        const float closeRate = 0.08f;

        for (size_t i = 0; i < cars.size(); i++) {
            Ent_Train* self = cars[i].get();
            Ent_Train* front;
            Ent_Train* rear;
            getCoupledNeighbors(i, &front, &rear);

            bool frontOpen = self->brakeValveFront && front != nullptr;
            bool rearOpen = self->brakeValveRear && rear != nullptr;

            double frontP = frontOpen ? front->BrakeLine : 0.0;
            double rearP = rearOpen ? rear->BrakeLine : 0.0;

            equalizeCoupledPressure(dT, self->BrakeLine,
                frontOpen ? &frontP : nullptr, self->brakeValveFront, rate, closeRate);
            if (frontOpen) front->BrakeLine = frontP;

            equalizeCoupledPressure(dT, self->BrakeLine,
                rearOpen ? &rearP : nullptr, self->brakeValveRear, rate, closeRate);
            if (rearOpen) rear->BrakeLine = rearP;
        }
    }

    void updateMovement(float dt) {

        float totalMass = 0.f;
        float totalForce = 0.f;
		float totalLength = 0.f;
        for (auto& t : cars) {
            totalMass += t->mass;
            totalForce += t->netForce;
			totalLength += t->mmlength / 1000.0f;
        }
        tailPos = getNextPosAlongTrack(-totalLength);

        float sharedAccel = totalForce / totalMass;
        float newSpeed = findActiveHead(cars).speed + sharedAccel * dt;

        for (auto& t : cars) {
            t->accel = sharedAccel;
            t->speed = newSpeed;
        }
    }

    struct TrackPos { int section = 0; float progress = 0; bool forward = true; } headPos, tailPos;

    bool advance(TrackPos& p, float ds) {
        const bool reversing = ds < 0.f;
        bool moveFwd = (p.forward != reversing);
        p.progress += moveFwd ? std::abs(ds) : -std::abs(ds);

        for (;;) {
            auto& s = map->sections[p.section];
            int nodeId; float overflow;
            if (moveFwd && p.progress >= s.length) { nodeId = s.nodeB; overflow = p.progress - s.length; }
            else if (!moveFwd && p.progress < 0.f) { nodeId = s.nodeA; overflow = -p.progress; }
            else break;

            auto& n = map->nodes[nodeId];
            int next = n.nextSection(p.section);
            if (next == -1) {
                p.progress = moveFwd ? s.length : 0.f;
                return true;
            }

            auto& ns = map->sections[next];
            moveFwd = (ns.nodeA == nodeId);
            p.section = next;
            p.progress = moveFwd ? overflow : ns.length - overflow;
            p.forward = (moveFwd != reversing);
        }
        return false;
    }

    Map* map = nullptr;

	void addDriverToHead(shared_ptr<Driver> driver) {
		auto& head = findActiveHead(cars);
		head.addDriver(driver);
	}

	void fixPosAtStart() {
		advance(headPos, cars.size() * cars[0]->mmlength / 1000.0f);
	}

	void drawPointAtHead(RenderWindow& window) {
        if(!map->minimapEnabled) return;
		auto& s = map->sections[headPos.section];
        float r = 5.f * map->metersPerPixel;
		CircleShape c{ r };
        View old = window.getView();
        window.setView(map->minimapView);
		c.setFillColor(Color::Blue);
        size_t idx = std::min(s.visualPoints.size() - 1, (size_t)(headPos.progress / s.length * s.visualPoints.size()));
		c.setPosition(s.visualPoints[idx]);
		c.setOrigin(Vector2f(r, r));
		window.draw(c);
		window.setView(old);
	}
    void drawTrainAtMinimap(RenderWindow& window) {
        if (!map->minimapEnabled) return;

        View old = window.getView();
        window.setView(map->minimapView);

        const float widthMeters = 2.68f;
        RectangleShape rect{ Vector2f(0.f, widthMeters) };
        rect.setOrigin(Vector2f(0.f, widthMeters / 2.f));
        rect.setFillColor(Color::Transparent);
        rect.setOutlineThickness(2.f * map->metersPerPixel);
        rect.setOutlineColor(sf::Color(70, 130, 180));

        auto samplePoint = [&](const TrackPos& pos) -> Vector2f {
            const auto& sec = map->sections[pos.section];
            if (sec.visualPoints.empty()) return { 0.f, 0.f };
            float ratio = (sec.length > 0.f) ? (pos.progress / sec.length) : 0.f;
            size_t idx = static_cast<size_t>(std::clamp(ratio, 0.f, 1.f) * static_cast<float>(sec.visualPoints.size() - 1));
            return sec.visualPoints[idx];
            };

        TrackPos pos1 = headPos;
        for (size_t i = 0; i < cars.size(); i++) {
            float lengthMeters = std::max(0.1f, cars[i]->mmlength / 1000.0f);
            rect.setSize(Vector2f(lengthMeters, widthMeters));

            TrackPos pos2 = pos1;
            advance(pos2, -lengthMeters);

            Vector2f p1 = samplePoint(pos1);
            Vector2f p2 = samplePoint(pos2);

            float angleRad = atan2(p2.y - p1.y, p2.x - p1.x);
            rect.setRotation(sf::degrees(angleRad * 180.f / M_PI));
            rect.setPosition(p1);
            window.draw(rect);

            pos1 = pos2;
        }

        window.setView(old);
    }
    TrackPos getNextPosAlongTrack(float distance) {
		TrackPos outPos = headPos;
		advance(outPos, distance);
		return outPos;
	}

    void applyTrackData() {
        auto& s = map->sections[headPos.section];
        for (auto& t : cars) {
            t->main750v = s.thirdRail ? s.voltage : 0;
            t->signSpeedLimit = s.signSpeedLimit;
            t->alsFreq = s.freq;
        }
    }
	void setSpeed(int speed) {
		for (auto& t : cars) {
            t->speed = speed;
		}
	}

    void updateTrack(float dt) {
		auto& headcar = findActiveHead(cars);
        float ds = headcar.speed * dt;
        if(advance(headPos, ds)) setSpeed(0);
        applyTrackData();
    }
    void checkDriverPosition() {
        for (size_t i = 0; i < cars.size(); ++i) {
            auto& t = cars[i];
            if (!t->activeDriver) continue;
            auto driver = t->activeDriver;
            const auto carStart = t->carIntStart;
            const auto carEnd = t->carIntStart + t->carIntLength;
            if (driver->localPos <= carStart and i > 0) {
                auto& prevCar = cars[i - 1];
                prevCar->addDriver(driver);
                driver->localPos = prevCar->carIntStart + prevCar->carIntLength - 1;
                t->removeDriver();
                float ofs = prevCar->mmlength / 1000.0f * METER_TO_PX * DRAW_SCALE;
                moveAllSprites(Vector2f(ofs, 0.f));
                offset += ofs;
            }
            else if (driver->localPos >= carEnd and i + 1 < cars.size()) {
                auto& nextCar = cars[i + 1];
                nextCar->addDriver(driver);
                driver->localPos = nextCar->carIntStart + 1;
                t->removeDriver();
                float ofs = nextCar->mmlength / 1000.0f * METER_TO_PX * DRAW_SCALE;
                moveAllSprites( -Vector2f(ofs , 0.f));
                offset -= ofs;
            }
        }
    }

	void moveAllSprites(Vector2f delta) {
		for (auto& t : cars) {
			t->setPos(t->getPos() + delta);
		}
	}
	float offset = 0;

	void update(float dT) {
        updateTrack(dT);
        updateWires();
        updateMovement(dT); 
        writeWagonCount();
        equalizeTrainLinePressure(dT);
        equalizeBrakeLinePressure(dT);
        checkDriverPosition();
    }


    void addWagon(unique_ptr<Ent_Train> wagon, int pos = INT_MAX) {
        if (cars.empty() or pos > cars.size()) cars.push_back(move(wagon));
        else cars.insert(cars.begin() + pos, move(wagon));
    }
    template <typename TrainType>
    void createConsist(int wagonCount, RenderWindow* window, AssetManager& tm) {
        addWagon(make_unique<TrainType>(0, window, tm, true));
        for (int i = 1; i < wagonCount; i++) {
            addWagon(make_unique<TrainType>(i, window, tm));
        }
    }
	Consist() = default;
    Consist splitTrain(int afterIndex) {
        Consist newTrain;
        auto splitIt = cars.begin() + afterIndex + 1;
		auto headIndex = findActiveHead(cars).wagonId;

        if (headIndex < afterIndex) {
            newTrain.cars.insert(newTrain.cars.end(),
                std::make_move_iterator(splitIt),
                std::make_move_iterator(cars.end()));
            cars.erase(splitIt, cars.end());
        }
        else {
            newTrain.cars.insert(newTrain.cars.end(),
                std::make_move_iterator(cars.begin()),
                std::make_move_iterator(splitIt));
            cars.erase(cars.begin(), splitIt);
        }
        newTrain.map = map;
        //newTrain.headPos = headPos; //redo
		newTrain.cars[0]->isHead = true;

        return newTrain;
    }
};

void renderingThread(RenderWindow* window,
    Consist& consist,
    tunnelSet& tunnels,
    atomic<bool>& running,
    tgui::Gui& gui,
    Console& console,
    atomic<bool>& renderFailed,
	Map& activeMap,
	shared_ptr<Driver> driver
)
{
    Font font;
    font.openFromFile("fonts\\consolas.ttf");
    Text fpsCounter{ font };
    Text simQualityCounter{ font };
    fpsCounter.setCharacterSize(24);
    fpsCounter.setFillColor(sf::Color::White);
    fpsCounter.setPosition(Vector2f(10.f, 10.f));
    simQualityCounter.setCharacterSize(24);
    simQualityCounter.setFillColor(sf::Color::White);
    simQualityCounter.setPosition(Vector2f(10.f, 40.f));
    window->setVerticalSyncEnabled(true);
    try {
        window->clear({ 0,0,0 });
        window->display();

        window->setActive(true);
        HWND hwnd = window->getNativeHandle();
        int   counter = 0;
        float fps = 0.f;
        auto  lastFpsTime = chrono::steady_clock::now();
        while (running.load() && window->isOpen()) {
            auto frameStart = chrono::steady_clock::now();
            window->clear();
            tunnels.draw();
			//consoleLog("Rendered tunnels");
            Vector2f trainOffset = driver->state != Driver::State::Seated ? Vector2f(window->getSize().x - driver->walking.getPosition().x - window->getSize().x, 0) : Vector2f(0.f, 0.f);
            for (auto& t : consist.cars) {
                t->drawLow();
            }
			driver->draw(window);
            for (auto& t : consist.cars) {
                t->drawHigh();
            }
           // consoleLog("Rendered trains");
            for (auto& t : consist.cars) {
                t->drawui();
            }
           // consoleLog("Rendered train ui");

            if (GetAsyncKeyState(VK_LWIN) & 0x8000 || GetAsyncKeyState(VK_RWIN) & 0x8000)
                ShowWindow(hwnd, SW_MINIMIZE);
            console.addBuffer();
            gui.draw();
            auto dt = chrono::duration_cast<chrono::seconds>(frameStart - lastFpsTime);
            if (dt.count() >= 1) {
                fps = counter / (double)dt.count();
                counter = 0;
                lastFpsTime = frameStart;
            }
            if (showfps) {
                fpsCounter.setString("FPS: " + to_string((int)fps));
                window->draw(fpsCounter);
            }
            if (simQuality) {
                simQualityCounter.setString("SQ: " + to_string(simSpeed/0.01f*100.f) + "%");
                window->draw(simQualityCounter);
            }

            activeMap.drawMinimap(*window);
			consist.drawPointAtHead(*window);
			consist.drawTrainAtMinimap(*window);
            window->display();
            ++counter;
        }
    }

    catch (const exception& e) {
        cerr << "Error when rendering: " << e.what() << "\n";
        window->setActive(false);
        renderFailed.store(true);
    }

}
void simulator(
    Consist& consist,
    tunnelSet& tunnels,
    MEventBus& bus,
    atomic<bool>& running,
    tgui::Gui& gui,
    Console& console,
    shared_ptr<Driver> driver)
{
    try {
        float lastOffset = 0.f;
        vector<MEvent> inputEvents;
        inputEvents.reserve(64);

        auto lastTime = chrono::steady_clock::now();

        while (running) {
            auto currentTime = chrono::steady_clock::now();
            chrono::duration<float> deltaTime = currentTime - lastTime;
            lastTime = currentTime;

            float dt = deltaTime.count();

            inputEvents.clear();
            bus.drainTo(inputEvents);
            consist.update(dt);
			driver->simulate(inputEvents, dt);

            for (auto& t : consist.cars) {
                t->sim(&inputEvents, dt);
            }

            simSpeed = dt;
            tunnels.simulate(dt * findActiveHead(consist.cars).speed * METER_TO_PX * DRAW_SCALE + consist.offset - lastOffset);
			lastOffset = consist.offset;
            auto target = currentTime + chrono::milliseconds(10);
            while (chrono::steady_clock::now() < target) {
                this_thread::yield();
            }
        }
    }
    catch (const exception& e) {
        cerr << "Error in simulation: " << e.what() << "\n";
        console.on();
    }
}
int main()
{
    srand(time(NULL));
    //_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
    ShowWindow(GetConsoleWindow(), 0);
    sf::ContextSettings settings;
    settings.antiAliasingLevel = 16;
    sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
    sf::RenderWindow window(desktop, "ASMS", sf::State::Fullscreen, settings);
    tgui::Gui gui{ window };

    Console console{ gui };
	//console = [&](string msg, tgui::Color color) { console.log(msg, color); };

    ConsoleBuf coutBuf(console, std::cout);
    ConsoleBuf cerrBuf(console, std::cerr, true);
    ConsoleBuf clogBuf(console, std::clog);
    ConsoleBuf sfErrBuf(console, sf::err(), true);


    try {

        //setupDebugBox(gui);

        AssetManager tm;
        Map activeMap{tm};
		activeMap.load("maps\\spl_kl-zv.asmsmap");
		activeMap.generateMiniMap(window.getSize());

        tunnelSet tunnels(&window, mg::emptyTex, activeMap);
        Consist consist;
		consist.map = &activeMap;
        auto driver = make_shared<Driver>(tm);

        consist.createConsist<Ent_Train_E>(5, &window, tm);
        consist.fixPosAtStart();

		consist.addDriverToHead(driver);

        for (auto& t : consist.cars) {
            t->setScale(DRAW_SCALE);
        }
        for (int i = 0; i < consist.cars.size(); i++) {
            sf::Sprite sprite = consist.cars[i]->getSprite(0);
            sf::Vector2f spp (sprite.getLocalBounds().size.x * sprite.getScale().x, sprite.getLocalBounds().size.y * sprite.getScale().y);
            float posy = (window.getSize().y / 2 - spp.y / 2);
			float posx = consist.cars[i]->mmlength / 1000.f * METER_TO_PX * DRAW_SCALE * i;
            Vector2f pos(posx, posy);
            consist.cars[i]->setPos(pos);
            consist.cars[i]->updatePos();
        }

        MEventBus bus;
        atomic<bool> running{ true };
        atomic<bool> renderFailed{ false };

        window.setActive(false);
        jthread renderThread(renderingThread, &window, ref(consist), ref(tunnels), ref(running), ref(gui), ref(console), ref(renderFailed), ref(activeMap), ref(driver));
        jthread simThread([&]() { simulator(consist, tunnels, bus, running, gui, console, driver); });

        while (window.isOpen()) {
            if (renderFailed.load()) {
                failureDraw(console, gui, &window);
            }
            while (const optional ev = window.pollEvent()) {
                gui.handleEvent(*ev);
                if (ev->is<Event::Closed>()) {
                    running.store(false);
                    if (renderThread.joinable()) renderThread.join();
                    if (simThread.joinable())    simThread.join();
                    window.close();
                }
                else if (ev->is<Event::MouseButtonPressed>() ||
                    ev->is<Event::MouseButtonReleased>())
                {
                    for (auto& t : consist.cars) t->ui.checkEvents(*ev);
					activeMap.minimapProcessMBPress(*ev, window);
                }
                else if (ev->is<Event::MouseMoved>()) {
                    for (auto& t : consist.cars) t->ui.checkEvents(*ev);
					if (activeMap.minimapEnabled && activeMap.fullscreen) {
                        auto* mm = ev->getIf<Event::MouseMoved>();
						if(activeMap.isMouseButtonHeld) {
							activeMap.moveMinimap(mm->position);
						}
					}
                }
				else if (auto* mws = ev->getIf<Event::MouseWheelScrolled>()) {
                    if (activeMap.minimapEnabled && activeMap.fullscreen) activeMap.zoomMinimap(-mws->delta < 0 ? 0.8f : 1.25f);
                }
                else if (const auto* kp = ev->getIf<Event::KeyPressed>()) {
                    if (kp->code == sf::Keyboard::Key::Grave)console.toggle();
                    if (!console.isVisible()) {
                        if (kp->code == sf::Keyboard::Key::M) activeMap.minimapEnabled = !activeMap.minimapEnabled;
                        if (kp->code == sf::Keyboard::Key::N and activeMap.minimapEnabled) {
                            activeMap.fullscreen = !activeMap.fullscreen;
                            activeMap.minimapCenter = { 0.f, 0.f };
                            activeMap.metersPerPixel = 10.f;
                            activeMap.updateMinimapView();
                            activeMap.initMinimapView(window.getSize());
                        }
                        MEvent m;
                        m.type = "KeyPressed";
                        m.sender = "window";
                        m.key = kp->code;
                        m.alt = kp->alt;
                        m.control = kp->control;
                        m.shift = kp->shift;
                        m.system = kp->system;
                        bus.emit(m);
                    }
                }
                else if (const auto* kp = ev->getIf<Event::KeyReleased>()) {
                    if (console.isVisible()) continue;
					MEvent m;
					m.type = "KeyReleased";
					m.sender = "window";
					m.key = kp->code;
					m.alt = kp->alt;
					m.control = kp->control;
					m.shift = kp->shift;
					m.system = kp->system;
					bus.emit(m);
                }

            }
            this_thread::sleep_for(chrono::milliseconds(30));
        }

        running.store(false);
        if (renderThread.joinable()) renderThread.join();
        if (simThread.joinable()) simThread.join();
        return 0;
    }
    catch (const exception& e) {
        cerr << "Error on startup/event gather: " << e.what() << "\n";
        console.on();
        failureDraw(console, gui, &window);
        return 1;
    }
}