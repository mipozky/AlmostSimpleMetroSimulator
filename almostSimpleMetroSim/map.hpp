#include "includes.hpp"
//#include "tunnel.hpp"
#include "AssetManager.hpp"
#include <fstream>
#include <sstream>
#include "MGraphics.hpp"
#pragma once 
#define MAP_API 2

using namespace std;
using namespace sf;

using ALSFreq = uint8_t;
enum : ALSFreq { F75 = 1, F125 = 2, F175 = 4, F225 = 8, F275 = 16, F325 = 32 };
enum class ALSSystem { S1of5, S2of6 };

struct tunnelType {
    Sprite mainSpr;
    Sprite switchSpr;
    Sprite endSpr;
    string textType;


    tunnelType(string name, Texture& tex, Texture& switchTex, Texture& endTex)
        : mainSpr(tex), switchSpr(switchTex), endSpr(endTex), textType(name) {
        mainSpr.setOrigin(Vector2f(0, tex.getSize().y / 2));
        switchSpr.setOrigin(Vector2f(0, switchTex.getSize().y / 2));
        endSpr.setOrigin(Vector2f(0, endTex.getSize().y / 2));
    }
};
struct Map {
    struct Node {
        enum switchState { STRAIGHT, DIVERGING };

		int id = -1;
        int toe = -1;
        int straight = -1;
        int diverging = -1;
        switchState state = STRAIGHT;
        Node(int id = -1, int toe = -1, int straight = -1, int diverging = -1)
            : id(id), toe(toe), straight(straight), diverging(diverging) {
        }
		Vector2f minimapPos; 

        bool isSwitch() const { return diverging != -1; }

        int nextSection(int fromSection) const {
            if (!isSwitch()) {
                if (fromSection == toe)      return straight;
                if (fromSection == straight) return toe;
                return -1;
            }
            if (fromSection == toe)
                return state == STRAIGHT ? straight : diverging;
            if (fromSection == straight || fromSection == diverging)
                return toe;
            return -1;
        }

        bool trailingAligned(int fromSection) const {
            if (!isSwitch()) return true;
            if (fromSection == straight) return state == STRAIGHT;
            if (fromSection == diverging) return state == DIVERGING;
            return true;
        }
    };

    struct Section {
        Section() = default;
        Section(int id,int a, int b, float length, float curvature, tunnelType t, AssetManager& tm)
            : nodeA(a), nodeB(b), length(length), curvature(curvature), tunnelTyp(t), id(id) {
        }
		int id = -1;
        int nodeA = -1;
        int nodeB = -1;
        float length = 0.f;
        float curvature = 0.f;
        bool occupied = false;
        ALSFreq freq = 0;
        int signSpeedLimit = 0;
        tunnelType tunnelTyp;
		bool thirdRail = true;
        int voltage = 750;
        int otherNode(int fromNode) const {
            if (fromNode == nodeA) return nodeB;
            if (fromNode == nodeB) return nodeA;
            return -1;
        }
		vector<Vector2f> visualPoints;
    };
    struct signalLamp {
		Sprite lamp;
		bool isOn = false;
		Color color = Color::White;
	    Vector2f offset;
        void updatePosition(Vector2f basePos) {
			lamp.setPosition(basePos + offset);
        }
    };
    struct Signal {
        enum class placement { A, B };
        int section = -1;
        placement place = placement::A;
        string name;
		vector<signalLamp> lamps;
        Signal(int section, placement place, string name)
            : section(section), place(place), name(std::move(name)) {
        }
    };

    vector<Node> nodes;
    vector<Section> sections;
    vector<Signal> signals;
    AssetManager& tm;
	unordered_map<string, tunnelType> tunnelTexs; 
	int switchVersion = 0;

    explicit Map(AssetManager& tm) : tm(tm) {}

    void updateSignals() {
        // TODO
    }

    float baseMinimapStepLen = 1;
    void minimapProcessSection(int fromNodeId, int sectionId, Vector2f basePos, float heading){
		auto& s = sections[sectionId];
		if (!s.visualPoints.empty()) return;
        int steps = max(1, static_cast<int>(std::ceil(s.length / baseMinimapStepLen)));
        float drawStep = s.length / static_cast<float>(steps);
        float workCurvature = fromNodeId == s.nodeB ? -s.curvature : s.curvature;
        for (int step = 0;step < steps; step++)
        {
            
            s.visualPoints.push_back(basePos);
			basePos += Vector2f(drawStep * cos(heading), drawStep * sin(heading));
			heading += workCurvature * drawStep;
        }
        s.visualPoints.push_back(basePos);

		auto& otherNode = nodes[s.otherNode(fromNodeId)];
		otherNode.minimapPos = basePos;

		bool curDir = !(sectionId == otherNode.toe);
        bool enteredFromB = (fromNodeId == s.nodeB);
        if (enteredFromB) reverse(s.visualPoints.begin(), s.visualPoints.end());

        if (otherNode.straight != -1) {
            minimapProcessSection(otherNode.id, otherNode.straight, basePos, heading + curDir * M_PI);
        }
        if (otherNode.toe != -1) {
            minimapProcessSection(otherNode.id, otherNode.toe, basePos, heading + !curDir * M_PI);
        }
        if (otherNode.diverging != -1) {
            minimapProcessSection(otherNode.id, otherNode.diverging, basePos, heading + curDir * M_PI);
        }

    }
    vector<VertexArray> minimapLines;

    View minimapView;
    float metersPerPixel = 10;
    Vector2f minimapCenter{ 0.f, 0.f };
    Vector2f minimapPixelSize{ 384.f, 216.f };
	bool minimapEnabled = 0;
	bool fullscreen = 0;

    void buildMinimapLines() {
        minimapLines.clear();
        for (const auto& s : sections) {
            VertexArray va(PrimitiveType::LineStrip);
            for (const auto& p : s.visualPoints) {
                va.append(Vertex{ p, Color::White });
            }
            minimapLines.push_back(std::move(va));
        }
        for (auto& n : nodes) {
            if (n.diverging != -1) {
				auto& s = n.state == Node::STRAIGHT ? sections[n.straight] : sections[n.diverging];
                VertexArray va(PrimitiveType::LineStrip);
                for (const auto& p : s.visualPoints) {
                    va.append(Vertex{ p, sf::Color(195, 75, 75) });
                }
                minimapLines.push_back(std::move(va));
            }
        }
    }

    void initMinimapView(Vector2u windowSize) {
        float w = fullscreen ? 1 : 0.3f;
        float h = fullscreen ? 1 : 0.3f;
		float xpos = fullscreen ? 0 : (1.f - w)/2.f;
        minimapView.setViewport(FloatRect({ xpos, 0.f }, { w, h }));
        minimapPixelSize = { windowSize.x * w, windowSize.y * h };
        updateMinimapView();
    }

	void setFullscreen(bool fs, Vector2u windowSize) {
		fullscreen = fs;
		initMinimapView(windowSize);
	}

    void updateMinimapView() {
        minimapView.setSize(minimapPixelSize * metersPerPixel);
        minimapView.setCenter(minimapCenter);
    }

    void zoomMinimap(float factor) {
        metersPerPixel = std::clamp(metersPerPixel * factor, 0.1f, 200.f);
        updateMinimapView();
    }
	Vector2i lastMousePos{ -1, -1 };
	bool isMouseButtonHeld = false;
    void moveMinimap(Vector2i newMousePos) {
        if (lastMousePos.x == -1 || lastMousePos.y == -1) {
            lastMousePos = newMousePos;
            return;
        }
        Vector2i delta = lastMousePos - newMousePos;
        lastMousePos = newMousePos;

        minimapCenter += Vector2f((float)delta.x, (float)delta.y) * metersPerPixel;
        updateMinimapView();
    }

    void minimapProcessMBPress(Event ev, RenderWindow& window) {
        if (!minimapEnabled) return;
        auto pressed = ev.getIf<Event::MouseButtonPressed>();
        auto released = ev.getIf<Event::MouseButtonReleased>();

        if (pressed && pressed->button == Mouse::Button::Left) {
            isMouseButtonHeld = true;
            lastMousePos = pressed->position;

            Vector2f mouseWorld = window.mapPixelToCoords(pressed->position, minimapView);

            for (auto& n : nodes) {
                if (!n.isSwitch()) continue;

                float dist = hypot(n.minimapPos.x - mouseWorld.x,
                    n.minimapPos.y - mouseWorld.y);
                if (dist <= 5.f * metersPerPixel) {
                    n.state = (n.state == Node::STRAIGHT) ? Node::DIVERGING : Node::STRAIGHT;
                    buildMinimapLines();
                    switchVersion++;
                    break;
                }
            }
        }
        if (released && released->button == Mouse::Button::Left) {
            isMouseButtonHeld = false;
            lastMousePos = { -1, -1 };
        }
    }

    void drawMinimap(RenderWindow& window) {
        if (!minimapEnabled) return;
        View old = window.getView();
        window.setView(minimapView);

        if (fullscreen) {
            RectangleShape rs{ minimapView.getSize() };
            rs.setPosition(minimapView.getCenter() - minimapView.getSize() / 2.f);
            rs.setFillColor(Color{ 0, 0, 0, 128 });
            window.draw(rs);
        }

        for (const auto& l : minimapLines) window.draw(l);
        window.setView(old);
    }


    void generateMiniMap(Vector2u winSize) {
		auto& firstNode = nodes[0];
		Vector2f nodePos(0.f, 0.f);
		firstNode.minimapPos = nodePos;
        if (firstNode.straight != -1) {
			minimapProcessSection(firstNode.id, firstNode.straight, nodePos, 0.f);
        }
		if (firstNode.toe != -1) {
			minimapProcessSection(firstNode.id, firstNode.toe, nodePos, 0.f + M_PI);
		}
		if (firstNode.diverging != -1) {
			minimapProcessSection(firstNode.id, firstNode.diverging, nodePos, 0.f);
		}
		initMinimapView(winSize);
        buildMinimapLines();
    }

    void load(const string& path) {
        ifstream file(path);
        if (!file.is_open()) {
			throw runtime_error("Failed to open map file: " + path);
            return;
        }
        string line;
		string mapData;
        while (getline(file, line)) {
			mapData.append(line);
			mapData.push_back('\n');
        }
		loadFromText(mapData);
    }
    void loadFromText(string mapData) {

        std::istringstream stream(mapData);
        std::string line;

		int sectionId = 0;
		int nodeId = 0;
		int signalId = 0;
        int mapAPI = -1;

        while (std::getline(stream, line)) {
            if (line.empty()) continue;

            std::istringstream iss(line);
            char type;
            if (!(iss >> type)) continue;

            if (type == 'N') {
                int toe, straight, diverging;
                if (iss >> toe >> straight >> diverging) {
                    nodes.emplace_back(nodeId, toe, straight, diverging);
                    nodeId++;
                }
            }
			else if (type == 'A') {
				int api;
				if (iss >> api) {
					mapAPI = api;
					if (api > MAP_API) cerr << "Warning: Map API version " << api << " is newer than the supported version " << MAP_API << ". Some features may not work correctly.\n";
				}
			}
            else if (type == 'S') {
                int a, b;
                float  curvature;
                std::string length, texture;
				
                if (iss >> a >> b >> length >> curvature >> texture) {
                    auto it = tunnelTexs.find(texture);
                    
                    if (it == tunnelTexs.end()) {
						cerr << "Warning: Texture '" << texture << "' not found for section " << sectionId << ". Using empty texture.\n";
                        sections.emplace_back(sectionId, a, b, length == "S" ? 10.f : std::stof(length), curvature, tunnelType{"empty", mg::emptyTex,mg::emptyTex,mg::emptyTex }, tm);
                    }
                    else {
                        float len = length == "S" ? it->second.mainSpr.getTexture().getSize().x / METER_TO_PX : std::stof(length);
                        sections.emplace_back(sectionId, a, b, len, curvature, it->second, tm);
                    }
                    sectionId++;
                }
            }
            else if (type == 'G') {
                int section;
                char place;
                std::string name;
                if (iss >> section >> place >> name) {
                    auto p = (place == 'A') ? Signal::placement::A : Signal::placement::B;
                    signals.emplace_back(section, p, name);
					signalId++;
                }
            }
			else if (type == 'T') {
				std::string name, mainTexture, endTexture, switchTexture;
				if (iss >> name >> mainTexture >> endTexture >> switchTexture) {
					tunnelTexs.insert_or_assign(name, tunnelType{name, tm.get<Texture>(mainTexture), tm.get<Texture>(switchTexture), tm.get<Texture>(endTexture)});
				}
			}
        }
		if (mapAPI == -1) cerr << "Warning: Map API version is not present in the map file. Some features may not work correctly.\n";
        cout << "Loaded map with " << nodeId << " nodes, " << sectionId << " sections, and " << signalId << " signals.\n";

    }
	
};