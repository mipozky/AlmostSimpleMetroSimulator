#pragma once
#include "includes.h"
#include <iostream>
#include <string>
#include <streambuf>
#include <ostream>
#include <mutex>

using namespace std;

//bool showfps;
extern bool showfps;
extern bool simQuality;
class Console {
public:
    Console(tgui::Gui& gui) {
        panel = tgui::Panel::create({ "50%", "45%" });
        panel->getRenderer()->setBackgroundColor({ 30, 30, 30, 220 });
        panel->setVisible(false);
        gui.add(panel);

        history = tgui::ChatBox::create();
        history->setSize({ "100%", "90%" });
        history->getRenderer()->setBackgroundColor(tgui::Color::Transparent);
        history->setLineLimit(500);
        history->setNewLinesBelowOthers(1);
        history->setLinesStartFromTop(1);
        history->setTextColor(tgui::Color::White);
        panel->add(history);

        input = tgui::EditBox::create();
        input->setSize({ "100%", "10%" });
        input->setPosition(0, "90%");
        input->getRenderer()->setTextColor(tgui::Color::White);
        input->setDefaultText("Enter command...");
        panel->add(input);

        input->onReturnKeyPress([this]() {
            auto text = input->getText().toStdString();
            if (!text.empty()) {
                handleCommand(text);
                input->setText("");
            }
            });
    }
    void setGui(tgui::Gui& gui) {
        panel = tgui::Panel::create({ "50%", "45%" });
        panel->getRenderer()->setBackgroundColor({ 30, 30, 30, 220 });
        panel->setVisible(false);
        gui.add(panel);

        history = tgui::ChatBox::create();
        history->setSize({ "100%", "90%" });
        history->getRenderer()->setBackgroundColor(tgui::Color::Transparent);
        history->setLineLimit(500);
        history->setNewLinesBelowOthers(1);
        history->setLinesStartFromTop(1);
        history->setTextColor(tgui::Color::White);
        panel->add(history);

        input = tgui::EditBox::create();
        input->setSize({ "100%", "10%" });
        input->setPosition(0, "90%");
        input->getRenderer()->setTextColor(tgui::Color::Black);
		input->getRenderer()->setTextColorFocused(tgui::Color::Black);
		input->getRenderer()->setTextColorDisabled(tgui::Color::Black);
        input->setDefaultText("Enter command...");
        panel->add(input);

        input->onReturnKeyPress([this]() {
            auto text = input->getText().toStdString();
            if (!text.empty()) {
                handleCommand(text);
                input->setText("");
            }
            });
    }
    Console() = default;
    void toggle() {
        panel->setVisible(!panel->isVisible());
        if (panel->isVisible()) input->setFocused(true);
    }
    void on() {
        panel->setVisible(true);
    }
    bool isVisible() const {
        return panel->isVisible();
    }
    void log(const string& msg) { log(msg, tgui::Color::White); }
    void log(const string& msg, const tgui::Color& color) {
        lock_guard<mutex> lk(m);
        buffer.emplace_back(msg, color);
    }

    void addBuffer() {
        vector<pair<string, tgui::Color>> pending;
        {
            lock_guard<mutex> lk(m);
            pending.swap(buffer);
        }
        for (auto& [text, color] : pending)
            history->addLine(text + "\n", color);
    }

	void addCommand(const string name, const function<void(string)> func) {
		commands.emplace_back(name, func);
	}

private:
    mutex m;
	vector<pair<string, tgui::Color>> buffer;
    void handleCommand(const string& comand) {
        try {
            log("> " + comand);
			string cmd = comand.substr(0, comand.find(' '));
            if (cmd == "clear") history->removeAllLines();
            else if (cmd == "exit") exit(0);
            else if (cmd == "toggleFps") showfps = !showfps;
			else if (cmd == "toggleSimQuality") simQuality = !simQuality;
			else if (cmd == "help") {
				log("Available commands:");
				log("  clear");
				log("  exit");
				log("  toggleFps");
				log("  toggleSimQuality");
                for (const auto& pair : commands) {
					log("  " + pair.first);
                }
			}
            else {
                bool found = false;
                for (const auto& pair : commands) {
                    if (pair.first == cmd) {
                        string args = (comand.size() > cmd.size()) ? comand.substr(cmd.size() + 1) : "";
                        pair.second(args);
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    log("Unknown: " + cmd);
                }
            }
        }
        catch (const exception& e) {
            log(string("Error: ") + e.what(), tgui::Color::Red);
        }
    }

	vector<pair<string, function<void(string)>>> commands;

    tgui::Panel::Ptr    panel;
    tgui::ChatBox::Ptr history;
    tgui::EditBox::Ptr  input;
};

class ConsoleBuf : public streambuf {
public:
    ConsoleBuf(Console& console, ostream& stream)
        : console_(console), stream_(stream), original_(stream.rdbuf(this))
    {
    }
    ConsoleBuf(Console& console, ostream& stream, bool error)
        : console_(console), stream_(stream), original_(stream.rdbuf(this))
    {
        this->error = error;
    }
    ~ConsoleBuf() {
        stream_.rdbuf(original_);
    }

protected:
    int overflow(int c) override {
        if (c == EOF) return EOF;
        buffer_ += static_cast<char>(c);
        if (c == '\n') flush_line();
        return c;
    }

    streamsize xsputn(const char* s, streamsize n) override {
        buffer_.append(s, n);
        auto pos = buffer_.rfind('\n');
        if (pos != string::npos) {
            flush_line();
        }
        return n;
    }

private:
    void flush_line() {

        if (!buffer_.empty() && buffer_.back() == '\n')
            buffer_.pop_back();
        if (!buffer_.empty())
            if (error) console_.log(buffer_, tgui::Color::Red);
            else console_.log(buffer_);
        buffer_.clear();

    }

    Console& console_;
    ostream& stream_;
    streambuf* original_;
    string     buffer_;
    bool error = false;
};
