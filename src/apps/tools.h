// Small tools that share one dock slot: IR remote, Wi-Fi analyzer, Bluetooth.
#pragma once
#include <string>
#include "../core/shell.h"

class Tool {
public:
    virtual ~Tool() {}
    virtual const char* name() const = 0;
    virtual Icon icon() const = 0;
    virtual const char* blurb() const = 0;        // one line in the menu
    virtual void open() {}
    virtual void close() {}
    virtual void tick() {}
    virtual bool key(const Key&) = 0;             // return false to leave the tool
    virtual void draw(Gfx&) = 0;
    virtual const char* help() const { return ""; }
    virtual bool wantsText() const { return false; }
    virtual bool animating() const { return false; }
    virtual std::string status() const { return ""; }
};

Tool* irTool();
Tool* wifiTool();
Tool* bleTool();
Tool* stopwatchTool();
Tool* timerTool();
Tool* alarmTool();
Tool* usbTool();
Tool* levelTool();
Tool* filesTool();
Tool* netTool();
Tool* btRemoteTool();
Tool* totpTool();
Tool* soundTool();
Tool* recordTool();
