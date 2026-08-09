#ifndef DLNA_RENDERER_H
#define DLNA_RENDERER_H

#include "config.h"

#if (ENABLE_DLNA == 1)

#include <Arduino.h>
#include <WiFiUdp.h>
#include <WebServer.h>

class DlnaRenderer {
public:
    DlnaRenderer();
    bool begin(WebServer* server);
    void end();
    void loop();

    static String currentUri;
    static String transportState; // "NO_MEDIA_PRESENT", "STOPPED", "PLAYING", "PAUSED_PLAYBACK"

private:
    WebServer* _server;
    WiFiUDP _udp;
    bool _running;

    void handleSsdpPackets();
    void sendSsdpAlive();
    void sendSsdpByeBye();

    unsigned long _lastAliveTime;

    static void handleDescription();
    static void handleAVTransportXML();
    static void handleConnectionManagerXML();
    static void handleAVTransportControl();
    static void handleConnectionManagerControl();
    static void handleRenderingControlXML();
    static void handleRenderingControlControl();
};

extern DlnaRenderer dlnaRenderer;

#endif // ENABLE_DLNA

#endif // DLNA_RENDERER_H
