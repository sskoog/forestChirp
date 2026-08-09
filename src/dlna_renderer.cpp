#include "config.h"

#if (ENABLE_DLNA == 1)

#include "dlna_renderer.h"
#include "audio_utils.h"
#include <WiFi.h>

DlnaRenderer dlnaRenderer;

String DlnaRenderer::currentUri = "";
String DlnaRenderer::transportState = "STOPPED";

static String unescapeXml(String str) {
    str.replace("&amp;", "&");
    str.replace("&lt;", "<");
    str.replace("&gt;", ">");
    str.replace("&quot;", "\"");
    str.replace("&apos;", "'");
    return str;
}

static String getHeaderValue(const String& req, String headerName) {
    headerName.toLowerCase();
    String reqLower = req;
    reqLower.toLowerCase();
    
    int pos = reqLower.indexOf(headerName);
    if (pos == -1) return "";
    
    int valStart = pos + headerName.length();
    int endLine = req.indexOf("\r\n", valStart);
    if (endLine == -1) endLine = req.indexOf("\n", valStart);
    if (endLine == -1) endLine = req.length();
    
    String val = req.substring(valStart, endLine);
    val.trim();
    return val;
}

static String extractXmlTag(const String& xml, String tagName) {
    int valStart = -1;
    String xmlLower = xml;
    xmlLower.toLowerCase();
    String tagLower = tagName;
    tagLower.toLowerCase();
    
    int searchPos = 0;
    while (true) {
        int pos = xmlLower.indexOf("<" + tagLower, searchPos);
        if (pos == -1) {
            pos = xmlLower.indexOf(":" + tagLower, searchPos);
            if (pos == -1) break;
            
            int openBracket = xml.lastIndexOf('<', pos);
            if (openBracket != -1) {
                pos = openBracket;
            } else {
                searchPos = pos + 1;
                continue;
            }
        }
        
        int closeBracket = xml.indexOf('>', pos);
        if (closeBracket == -1) break;
        
        valStart = closeBracket + 1;
        
        int endTagPos = xmlLower.indexOf("</", valStart);
        while (endTagPos != -1) {
            int endTagClose = xml.indexOf('>', endTagPos);
            if (endTagClose == -1) break;
            
            String endTagName = xmlLower.substring(endTagPos + 2, endTagClose);
            if (endTagName.endsWith(tagLower)) {
                return xml.substring(valStart, endTagPos);
            }
            endTagPos = xmlLower.indexOf("</", endTagClose);
        }
        break;
    }
    return "";
}

DlnaRenderer::DlnaRenderer() : _server(nullptr), _running(false), _lastAliveTime(0) {}

bool DlnaRenderer::begin(WebServer* server) {
    if (_running) return true;
    _server = server;

    // 1. Setup SSDP multicast UDP listener
    if (!_udp.beginMulticast(IPAddress(239, 255, 255, 250), 1900)) {
        Serial.println("[DLNA] Error: Failed to join multicast group!");
        return false;
    }

    // 2. Setup WebServer URL endpoints
    _server->on("/description.xml", HTTP_GET, handleDescription);
    _server->on("/AVTransport.xml", HTTP_GET, handleAVTransportXML);
    _server->on("/ConnectionManager.xml", HTTP_GET, handleConnectionManagerXML);
    _server->on("/RenderingControl.xml", HTTP_GET, handleRenderingControlXML);
    _server->on("/AVTransport/control", HTTP_POST, handleAVTransportControl);
    _server->on("/ConnectionManager/control", HTTP_POST, handleConnectionManagerControl);
    _server->on("/RenderingControl/control", HTTP_POST, handleRenderingControlControl);

    _running = true;
    _lastAliveTime = millis();
    
    // Broadcast initial ALIVE notification
    sendSsdpAlive();
    Serial.println("[DLNA] Media Renderer successfully initialized and listening.");
    return true;
}

void DlnaRenderer::end() {
    if (!_running) return;

    // Send SSDP BYEBYE broadcast
    sendSsdpByeBye();

    _udp.stop();
    _running = false;
    Serial.println("[DLNA] Media Renderer stopped.");
}

void DlnaRenderer::loop() {
    if (!_running) return;

    // Process incoming search requests
    handleSsdpPackets();

    // Periodically broadcast alive status (every 30 seconds)
    if (millis() - _lastAliveTime > 30000) {
        sendSsdpAlive();
        _lastAliveTime = millis();
    }
}

void DlnaRenderer::handleSsdpPackets() {
    int packetSize = _udp.parsePacket();
    if (packetSize) {
        char buffer[512];
        int len = _udp.read(buffer, sizeof(buffer) - 1);
        if (len > 0) {
            buffer[len] = '\0';
            String req = String(buffer);
            if (req.indexOf("M-SEARCH") != -1) {
                String st = getHeaderValue(req, "ST:");
                if (st.length() > 0) {
                    bool match = false;
                    String replyST = st;
                    String replyUSN = "";
                    
                    char uuid[64];
                    snprintf(uuid, sizeof(uuid), "uuid:forestChirp-Node-%c-1234", (char)('A' + NODE_ID));

                    if (st == "ssdp:all") {
                        replyST = "urn:schemas-upnp-org:device:MediaRenderer:1";
                        replyUSN = String(uuid) + "::urn:schemas-upnp-org:device:MediaRenderer:1";
                        match = true;
                    } else if (st == "upnp:rootdevice") {
                        replyUSN = String(uuid) + "::upnp:rootdevice";
                        match = true;
                    } else if (st == uuid) {
                        replyUSN = String(uuid);
                        match = true;
                    } else if (st == "urn:schemas-upnp-org:device:MediaRenderer:1") {
                        replyUSN = String(uuid) + "::urn:schemas-upnp-org:device:MediaRenderer:1";
                        match = true;
                    } else if (st == "urn:schemas-upnp-org:service:AVTransport:1") {
                        replyUSN = String(uuid) + "::urn:schemas-upnp-org:service:AVTransport:1";
                        match = true;
                    } else if (st == "urn:schemas-upnp-org:service:ConnectionManager:1") {
                        replyUSN = String(uuid) + "::urn:schemas-upnp-org:service:ConnectionManager:1";
                        match = true;
                    }

                    Serial.printf("[SSDP] Received M-SEARCH from %s:%u (Target: %s) -> Match: %s\n", 
                                  _udp.remoteIP().toString().c_str(), 
                                  _udp.remotePort(), 
                                  st.c_str(), 
                                  match ? "YES" : "NO");

                    if (match) {
                        // Reply to the requester's IP and port
                        IPAddress remoteIp = _udp.remoteIP();
                        uint16_t remotePort = _udp.remotePort();

                        IPAddress localIp = WiFi.localIP();
                        char response[512];
                        snprintf(response, sizeof(response),
                            "HTTP/1.1 200 OK\r\n"
                            "CACHE-CONTROL: max-age=1800\r\n"
                            "EXT:\r\n"
                            "LOCATION: http://%s:80/description.xml\r\n"
                            "SERVER: Arduino/1.0 UPnP/1.1 forestChirp/1.0\r\n"
                            "ST: %s\r\n"
                            "USN: %s\r\n"
                            "BOOTID.UPNP.ORG: 1\r\n"
                            "\r\n",
                            localIp.toString().c_str(),
                            replyST.c_str(),
                            replyUSN.c_str()
                        );

                        _udp.beginPacket(remoteIp, remotePort);
                        _udp.write((const uint8_t*)response, strlen(response));
                        _udp.endPacket();
                        Serial.printf("[SSDP] Sent unicast response for target: %s\n", replyST.c_str());
                    }
                }
            }
        }
    }
}

void DlnaRenderer::sendSsdpAlive() {
    IPAddress localIp = WiFi.localIP();
    
    // Send 3 separate alive notifications to comply with the UPnP rootdevice specification
    for (int i = 0; i < 3; i++) {
        char nt[128];
        char usn[256];
        
        if (i == 0) {
            snprintf(nt, sizeof(nt), "upnp:rootdevice");
            snprintf(usn, sizeof(usn), "uuid:forestChirp-Node-%c-1234::upnp:rootdevice", (char)('A' + NODE_ID));
        } else if (i == 1) {
            snprintf(nt, sizeof(nt), "uuid:forestChirp-Node-%c-1234", (char)('A' + NODE_ID));
            snprintf(usn, sizeof(usn), "uuid:forestChirp-Node-%c-1234", (char)('A' + NODE_ID));
        } else {
            snprintf(nt, sizeof(nt), "urn:schemas-upnp-org:device:MediaRenderer:1");
            snprintf(usn, sizeof(usn), "uuid:forestChirp-Node-%c-1234::urn:schemas-upnp-org:device:MediaRenderer:1", (char)('A' + NODE_ID));
        }

        char notify[512];
        snprintf(notify, sizeof(notify),
            "NOTIFY * HTTP/1.1\r\n"
            "HOST: 239.255.255.250:1900\r\n"
            "CACHE-CONTROL: max-age=1800\r\n"
            "LOCATION: http://%s:80/description.xml\r\n"
            "SERVER: Arduino/1.0 UPnP/1.1 forestChirp/1.0\r\n"
            "NT: %s\r\n"
            "NTS: ssdp:alive\r\n"
            "USN: %s\r\n"
            "BOOTID.UPNP.ORG: 1\r\n"
            "\r\n",
            localIp.toString().c_str(),
            nt,
            usn
        );

        _udp.beginPacket(IPAddress(239, 255, 255, 250), 1900);
        _udp.write((const uint8_t*)notify, strlen(notify));
        _udp.endPacket();
    }
}

void DlnaRenderer::sendSsdpByeBye() {
    // Send 3 separate byebye notifications to comply with the UPnP rootdevice specification
    for (int i = 0; i < 3; i++) {
        char nt[128];
        char usn[256];
        
        if (i == 0) {
            snprintf(nt, sizeof(nt), "upnp:rootdevice");
            snprintf(usn, sizeof(usn), "uuid:forestChirp-Node-%c-1234::upnp:rootdevice", (char)('A' + NODE_ID));
        } else if (i == 1) {
            snprintf(nt, sizeof(nt), "uuid:forestChirp-Node-%c-1234", (char)('A' + NODE_ID));
            snprintf(usn, sizeof(usn), "uuid:forestChirp-Node-%c-1234", (char)('A' + NODE_ID));
        } else {
            snprintf(nt, sizeof(nt), "urn:schemas-upnp-org:device:MediaRenderer:1");
            snprintf(usn, sizeof(usn), "uuid:forestChirp-Node-%c-1234::urn:schemas-upnp-org:device:MediaRenderer:1", (char)('A' + NODE_ID));
        }

        char notify[512];
        snprintf(notify, sizeof(notify),
            "NOTIFY * HTTP/1.1\r\n"
            "HOST: 239.255.255.250:1900\r\n"
            "NT: %s\r\n"
            "NTS: ssdp:byebye\r\n"
            "USN: %s\r\n"
            "BOOTID.UPNP.ORG: 1\r\n"
            "\r\n",
            nt,
            usn
        );

        _udp.beginPacket(IPAddress(239, 255, 255, 250), 1900);
        _udp.write((const uint8_t*)notify, strlen(notify));
        _udp.endPacket();
    }
}

void DlnaRenderer::handleDescription() {
    Serial.println("[HTTP] /description.xml requested.");
    char xml[2048];
    snprintf(xml, sizeof(xml),
        "<?xml version=\"1.0\"?>\r\n"
        "<root xmlns=\"urn:schemas-upnp-org:device-1-0\">\r\n"
        "  <specVersion><major>1</major><minor>0</minor></specVersion>\r\n"
        "  <device>\r\n"
        "    <deviceType>urn:schemas-upnp-org:device:MediaRenderer:1</deviceType>\r\n"
        "    <friendlyName>forestChirp Node %c</friendlyName>\r\n"
        "    <manufacturer>Borderland</manufacturer>\r\n"
        "    <modelName>forestChirp Renderer</modelName>\r\n"
        "    <UDN>uuid:forestChirp-Node-%c-1234</UDN>\r\n"
        "    <serviceList>\r\n"
        "      <service>\r\n"
        "        <serviceType>urn:schemas-upnp-org:service:AVTransport:1</serviceType>\r\n"
        "        <serviceId>urn:upnp-org:serviceId:AVTransport</serviceId>\r\n"
        "        <SCPDURL>/AVTransport.xml</SCPDURL>\r\n"
        "        <controlURL>/AVTransport/control</controlURL>\r\n"
        "        <eventSubURL>/AVTransport/event</eventSubURL>\r\n"
        "      </service>\r\n"
        "      <service>\r\n"
        "        <serviceType>urn:schemas-upnp-org:service:ConnectionManager:1</serviceType>\r\n"
        "        <serviceId>urn:upnp-org:serviceId:ConnectionManager</serviceId>\r\n"
        "        <SCPDURL>/ConnectionManager.xml</SCPDURL>\r\n"
        "        <controlURL>/ConnectionManager/control</controlURL>\r\n"
        "        <eventSubURL>/ConnectionManager/event</eventSubURL>\r\n"
        "      </service>\r\n"
        "      <service>\r\n"
        "        <serviceType>urn:schemas-upnp-org:service:RenderingControl:1</serviceType>\r\n"
        "        <serviceId>urn:upnp-org:serviceId:RenderingControl</serviceId>\r\n"
        "        <SCPDURL>/RenderingControl.xml</SCPDURL>\r\n"
        "        <controlURL>/RenderingControl/control</controlURL>\r\n"
        "        <eventSubURL>/RenderingControl/event</eventSubURL>\r\n"
        "      </service>\r\n"
        "    </serviceList>\r\n"
        "  </device>\r\n"
        "</root>\r\n",
        (char)('A' + NODE_ID),
        (char)('A' + NODE_ID)
    );
    dlnaRenderer._server->send(200, "text/xml", xml);
}

void DlnaRenderer::handleAVTransportXML() {
    Serial.println("[HTTP] /AVTransport.xml requested.");
    const char* xml = 
        "<?xml version=\"1.0\"?>\r\n"
        "<scpd xmlns=\"urn:schemas-upnp-org:service-1-0\">\r\n"
        "  <specVersion><major>1</major><minor>0</minor></specVersion>\r\n"
        "  <actionList>\r\n"
        "    <action>\r\n"
        "      <name>SetAVTransportURI</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "        <argument><name>CurrentURI</name><direction>in</direction><relatedStateVariable>AVTransportURI</relatedStateVariable></argument>\r\n"
        "        <argument><name>CurrentURIMetaData</name><direction>in</direction><relatedStateVariable>AVTransportURIMetaData</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "    <action>\r\n"
        "      <name>GetMediaInfo</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "        <argument><name>NrTracks</name><direction>out</direction><relatedStateVariable>NumberOfTracks</relatedStateVariable></argument>\r\n"
        "        <argument><name>MediaDuration</name><direction>out</direction><relatedStateVariable>CurrentMediaDuration</relatedStateVariable></argument>\r\n"
        "        <argument><name>CurrentURI</name><direction>out</direction><relatedStateVariable>AVTransportURI</relatedStateVariable></argument>\r\n"
        "        <argument><name>CurrentURIMetaData</name><direction>out</direction><relatedStateVariable>AVTransportURIMetaData</relatedStateVariable></argument>\r\n"
        "        <argument><name>NextURI</name><direction>out</direction><relatedStateVariable>NextAVTransportURI</relatedStateVariable></argument>\r\n"
        "        <argument><name>NextURIMetaData</name><direction>out</direction><relatedStateVariable>NextAVTransportURIMetaData</relatedStateVariable></argument>\r\n"
        "        <argument><name>PlayMedium</name><direction>out</direction><relatedStateVariable>PlaybackStorageMedium</relatedStateVariable></argument>\r\n"
        "        <argument><name>RecordMedium</name><direction>out</direction><relatedStateVariable>RecordStorageMedium</relatedStateVariable></argument>\r\n"
        "        <argument><name>WriteStatus</name><direction>out</direction><relatedStateVariable>RecordMediumWriteStatus</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "    <action>\r\n"
        "      <name>GetTransportInfo</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "        <argument><name>CurrentTransportState</name><direction>out</direction><relatedStateVariable>TransportState</relatedStateVariable></argument>\r\n"
        "        <argument><name>CurrentTransportStatus</name><direction>out</direction><relatedStateVariable>TransportStatus</relatedStateVariable></argument>\r\n"
        "        <argument><name>CurrentSpeed</name><direction>out</direction><relatedStateVariable>TransportPlaySpeed</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "    <action>\r\n"
        "      <name>GetPositionInfo</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "        <argument><name>Track</name><direction>out</direction><relatedStateVariable>CurrentTrack</relatedStateVariable></argument>\r\n"
        "        <argument><name>TrackDuration</name><direction>out</direction><relatedStateVariable>CurrentTrackDuration</relatedStateVariable></argument>\r\n"
        "        <argument><name>TrackMetaData</name><direction>out</direction><relatedStateVariable>CurrentTrackMetaData</relatedStateVariable></argument>\r\n"
        "        <argument><name>TrackURI</name><direction>out</direction><relatedStateVariable>CurrentTrackURI</relatedStateVariable></argument>\r\n"
        "        <argument><name>RelTime</name><direction>out</direction><relatedStateVariable>RelativeTimePosition</relatedStateVariable></argument>\r\n"
        "        <argument><name>AbsTime</name><direction>out</direction><relatedStateVariable>AbsoluteTimePosition</relatedStateVariable></argument>\r\n"
        "        <argument><name>RelCount</name><direction>out</direction><relatedStateVariable>RelativeCounterPosition</relatedStateVariable></argument>\r\n"
        "        <argument><name>AbsCount</name><direction>out</direction><relatedStateVariable>AbsoluteCounterPosition</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "    <action>\r\n"
        "      <name>GetDeviceCapabilities</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "        <argument><name>PlayMedia</name><direction>out</direction><relatedStateVariable>PossiblePlaybackStorageMedia</relatedStateVariable></argument>\r\n"
        "        <argument><name>RecMedia</name><direction>out</direction><relatedStateVariable>PossibleRecordStorageMedia</relatedStateVariable></argument>\r\n"
        "        <argument><name>RecQualityModes</name><direction>out</direction><relatedStateVariable>PossibleRecordQualityModes</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "    <action>\r\n"
        "      <name>GetTransportSettings</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "        <argument><name>PlayMode</name><direction>out</direction><relatedStateVariable>CurrentPlayMode</relatedStateVariable></argument>\r\n"
        "        <argument><name>RecQualityMode</name><direction>out</direction><relatedStateVariable>CurrentRecordQualityMode</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "    <action>\r\n"
        "      <name>Play</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "        <argument><name>Speed</name><direction>in</direction><relatedStateVariable>TransportPlaySpeed</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "    <action>\r\n"
        "      <name>Stop</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "    <action>\r\n"
        "      <name>Pause</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "  </actionList>\r\n"
        "  <serviceStateTable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>AVTransportURI</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>AVTransportURIMetaData</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>TransportState</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>TransportStatus</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>TransportPlaySpeed</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>A_ARG_TYPE_InstanceID</name><dataType>ui4</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>NumberOfTracks</name><dataType>ui4</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>CurrentMediaDuration</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>NextAVTransportURI</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>NextAVTransportURIMetaData</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>PlaybackStorageMedium</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>RecordStorageMedium</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>RecordMediumWriteStatus</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>CurrentTrack</name><dataType>ui4</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>CurrentTrackDuration</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>CurrentTrackMetaData</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>CurrentTrackURI</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>RelativeTimePosition</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>AbsoluteTimePosition</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>RelativeCounterPosition</name><dataType>i4</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>AbsoluteCounterPosition</name><dataType>i4</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>PossiblePlaybackStorageMedia</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>PossibleRecordStorageMedia</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>PossibleRecordQualityModes</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>CurrentPlayMode</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>CurrentRecordQualityMode</name><dataType>string</dataType></stateVariable>\r\n"
        "  </serviceStateTable>\r\n"
        "</scpd>\r\n";
    dlnaRenderer._server->send(200, "text/xml", xml);
}

void DlnaRenderer::handleConnectionManagerXML() {
    Serial.println("[HTTP] /ConnectionManager.xml requested.");
    const char* xml = 
        "<?xml version=\"1.0\"?>\r\n"
        "<scpd xmlns=\"urn:schemas-upnp-org:service-1-0\">\r\n"
        "  <specVersion><major>1</major><minor>0</minor></specVersion>\r\n"
        "  <actionList>\r\n"
        "    <action>\r\n"
        "      <name>GetProtocolInfo</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument>\r\n"
        "          <name>Source</name>\r\n"
        "          <direction>out</direction>\r\n"
        "          <relatedStateVariable>SourceProtocolInfo</relatedStateVariable>\r\n"
        "        </argument>\r\n"
        "        <argument>\r\n"
        "          <name>Sink</name>\r\n"
        "          <direction>out</direction>\r\n"
        "          <relatedStateVariable>SinkProtocolInfo</relatedStateVariable>\r\n"
        "        </argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "  </actionList>\r\n"
        "  <serviceStateTable>\r\n"
        "    <stateVariable sendEvents=\"no\">\r\n"
        "      <name>SourceProtocolInfo</name>\r\n"
        "      <dataType>string</dataType>\r\n"
        "    </stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\">\r\n"
        "      <name>SinkProtocolInfo</name>\r\n"
        "      <dataType>string</dataType>\r\n"
        "    </stateVariable>\r\n"
        "  </serviceStateTable>\r\n"
        "</scpd>\r\n";
    dlnaRenderer._server->send(200, "text/xml", xml);
}

void DlnaRenderer::handleAVTransportControl() {
    String body = dlnaRenderer._server->arg("plain");
    String responseXml = "";
    
    String action = "Unknown";
    if (body.indexOf("SetAVTransportURI") != -1) action = "SetAVTransportURI";
    else if (body.indexOf("GetMediaInfo") != -1) action = "GetMediaInfo";
    else if (body.indexOf("Play") != -1) action = "Play";
    else if (body.indexOf("Stop") != -1) action = "Stop";
    else if (body.indexOf("Pause") != -1) action = "Pause";
    else if (body.indexOf("GetTransportInfo") != -1) action = "GetTransportInfo";
    else if (body.indexOf("GetPositionInfo") != -1) action = "GetPositionInfo";
    else if (body.indexOf("GetDeviceCapabilities") != -1) action = "GetDeviceCapabilities";
    else if (body.indexOf("GetTransportSettings") != -1) action = "GetTransportSettings";
    
    Serial.printf("[HTTP] /AVTransport/control POST request received. Action: %s\n", action.c_str());

    if (body.indexOf("SetAVTransportURI") != -1) {
        String extractedUri = extractXmlTag(body, "CurrentURI");
        if (extractedUri.length() > 0) {
            currentUri = unescapeXml(extractedUri);
            Serial.printf("[DLNA] Set URI: %s\n", currentUri.c_str());
        } else {
            // Fallback to manual parsing just in case
            int uriStart = body.indexOf("<CurrentURI>");
            int uriEnd = body.indexOf("</CurrentURI>");
            if (uriStart != -1 && uriEnd != -1) {
                currentUri = body.substring(uriStart + 12, uriEnd);
                currentUri = unescapeXml(currentUri);
                Serial.printf("[DLNA] Set URI (fallback): %s\n", currentUri.c_str());
            } else {
                Serial.println("[DLNA] Warning: Could not extract CurrentURI from SOAP body!");
            }
        }
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:SetAVTransportURIResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\" />\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
        transportState = "STOPPED";
    }
    else if (body.indexOf("Play") != -1) {
        Serial.println("[DLNA] Play command received.");
        if (currentUri.length() > 0) {
            playSoundFromURL(currentUri);
            transportState = "PLAYING";
        }
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:PlayResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\" />\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
    }
    else if (body.indexOf("Stop") != -1) {
        Serial.println("[DLNA] Stop command received.");
        stopAudioStreams();
        muteAmplifier();
        transportState = "STOPPED";
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:StopResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\" />\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
    }
    else if (body.indexOf("Pause") != -1) {
        Serial.println("[DLNA] Pause command received.");
        stopAudioStreams();
        muteAmplifier();
        transportState = "PAUSED_PLAYBACK";
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:PauseResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\" />\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
    }
    else if (body.indexOf("GetTransportInfo") != -1) {
        // Match state to actual play state
        if (mp3 && mp3->isRunning()) {
            transportState = "PLAYING";
        } else {
            if (transportState == "PLAYING") {
                transportState = "STOPPED"; // Playback finished
            }
        }
        
        char xml[512];
        snprintf(xml, sizeof(xml),
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:GetTransportInfoResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\">\r\n"
            "      <CurrentTransportState>%s</CurrentTransportState>\r\n"
            "      <CurrentTransportStatus>OK</CurrentTransportStatus>\r\n"
            "      <CurrentSpeed>1</CurrentSpeed>\r\n"
            "    </u:GetTransportInfoResponse>\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n",
            transportState.c_str()
        );
        responseXml = String(xml);
    }
    else if (body.indexOf("GetMediaInfo") != -1) {
        char xml[1024];
        snprintf(xml, sizeof(xml),
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:GetMediaInfoResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\">\r\n"
            "      <NrTracks>1</NrTracks>\r\n"
            "      <MediaDuration>0:00:00</MediaDuration>\r\n"
            "      <CurrentURI>%s</CurrentURI>\r\n"
            "      <CurrentURIMetaData></CurrentURIMetaData>\r\n"
            "      <NextURI></NextURI>\r\n"
            "      <NextURIMetaData></NextURIMetaData>\r\n"
            "      <PlayMedium>NETWORK</PlayMedium>\r\n"
            "      <RecordMedium>NOT_IMPLEMENTED</RecordMedium>\r\n"
            "      <WriteStatus>NOT_WRITABLE</WriteStatus>\r\n"
            "    </u:GetMediaInfoResponse>\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n",
            currentUri.c_str()
        );
        responseXml = String(xml);
    }
    else if (body.indexOf("GetPositionInfo") != -1) {
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:GetPositionInfoResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\">\r\n"
            "      <Track>1</Track>\r\n"
            "      <TrackDuration>0:00:00</TrackDuration>\r\n"
            "      <TrackMetaData></TrackMetaData>\r\n"
            "      <TrackURI></TrackURI>\r\n"
            "      <RelTime>0:00:00</RelTime>\r\n"
            "      <AbsTime>0:00:00</AbsTime>\r\n"
            "      <RelCount>2147483647</RelCount>\r\n"
            "      <AbsCount>2147483647</AbsCount>\r\n"
            "    </u:GetPositionInfoResponse>\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
    }
    else if (body.indexOf("GetDeviceCapabilities") != -1) {
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:GetDeviceCapabilitiesResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\">\r\n"
            "      <PlayMedia>Format:audio/mpeg,Format:audio/mp3,Format:audio/wav,Format:audio/x-wav</PlayMedia>\r\n"
            "      <RecMedia>NOT_IMPLEMENTED</RecMedia>\r\n"
            "      <RecQualityModes>NOT_IMPLEMENTED</RecQualityModes>\r\n"
            "    </u:GetDeviceCapabilitiesResponse>\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
    }
    else if (body.indexOf("GetTransportSettings") != -1) {
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:GetTransportSettingsResponse xmlns:u=\"urn:schemas-upnp-org:service:AVTransport:1\">\r\n"
            "      <PlayMode>NORMAL</PlayMode>\r\n"
            "      <RecQualityMode>NOT_IMPLEMENTED</RecQualityMode>\r\n"
            "    </u:GetTransportSettingsResponse>\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
    }
    else {
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <s:Fault>\r\n"
            "      <faultcode>s:Client</faultcode>\r\n"
            "      <faultstring>UPnPError</faultstring>\r\n"
            "    </s:Fault>\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
    }

    dlnaRenderer._server->send(200, "text/xml", responseXml);
}

void DlnaRenderer::handleConnectionManagerControl() {
    Serial.println("[HTTP] /ConnectionManager/control POST request received.");
    const char* xml = 
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
        "  <s:Body>\r\n"
        "    <u:GetProtocolInfoResponse xmlns:u=\"urn:schemas-upnp-org:service:ConnectionManager:1\">\r\n"
        "      <Source></Source>\r\n"
        "      <Sink>http-get:*:audio/mpeg:DLNA.ORG_PN=MP3;DLNA.ORG_OP=01;DLNA.ORG_CI=0;DLNA.ORG_FLAGS=01700000000000000000000000000000,http-get:*:audio/mp3:*,http-get:*:audio/wav:DLNA.ORG_PN=LPCM;DLNA.ORG_OP=01;DLNA.ORG_CI=0;DLNA.ORG_FLAGS=01700000000000000000000000000000,http-get:*:audio/x-wav:*,http-get:*:audio/mpeg:*,http-get:*:audio/x-mpeg:*</Sink>\r\n"
        "    </u:GetProtocolInfoResponse>\r\n"
        "  </s:Body>\r\n"
        "</s:Envelope>\r\n";
    dlnaRenderer._server->send(200, "text/xml", xml);
}

void DlnaRenderer::handleRenderingControlXML() {
    Serial.println("[HTTP] /RenderingControl.xml requested.");
    const char* xml = 
        "<?xml version=\"1.0\"?>\r\n"
        "<scpd xmlns=\"urn:schemas-upnp-org:service-1-0\">\r\n"
        "  <specVersion><major>1</major><minor>0</minor></specVersion>\r\n"
        "  <actionList>\r\n"
        "    <action>\r\n"
        "      <name>GetMute</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "        <argument><name>Channel</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_Channel</relatedStateVariable></argument>\r\n"
        "        <argument><name>CurrentMute</name><direction>out</direction><relatedStateVariable>Mute</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "    <action>\r\n"
        "      <name>GetVolume</name>\r\n"
        "      <argumentList>\r\n"
        "        <argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>\r\n"
        "        <argument><name>Channel</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_Channel</relatedStateVariable></argument>\r\n"
        "        <argument><name>CurrentVolume</name><direction>out</direction><relatedStateVariable>Volume</relatedStateVariable></argument>\r\n"
        "      </argumentList>\r\n"
        "    </action>\r\n"
        "  </actionList>\r\n"
        "  <serviceStateTable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>Mute</name><dataType>boolean</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>Volume</name><dataType>ui2</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>A_ARG_TYPE_Channel</name><dataType>string</dataType></stateVariable>\r\n"
        "    <stateVariable sendEvents=\"no\"><name>A_ARG_TYPE_InstanceID</name><dataType>ui4</dataType></stateVariable>\r\n"
        "  </serviceStateTable>\r\n"
        "</scpd>\r\n";
    dlnaRenderer._server->send(200, "text/xml", xml);
}

void DlnaRenderer::handleRenderingControlControl() {
    String body = dlnaRenderer._server->arg("plain");
    Serial.printf("[HTTP] /RenderingControl/control POST received. Action: %s\n", 
                  (body.indexOf("GetVolume") != -1) ? "GetVolume" : 
                  (body.indexOf("GetMute") != -1) ? "GetMute" : "Unknown");
                  
    String responseXml = "";

    if (body.indexOf("GetVolume") != -1) {
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:GetVolumeResponse xmlns:u=\"urn:schemas-upnp-org:service:RenderingControl:1\">\r\n"
            "      <CurrentVolume>50</CurrentVolume>\r\n"
            "    </u:GetVolumeResponse>\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
    }
    else if (body.indexOf("GetMute") != -1) {
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <u:GetMuteResponse xmlns:u=\"urn:schemas-upnp-org:service:RenderingControl:1\">\r\n"
            "      <CurrentMute>0</CurrentMute>\r\n"
            "    </u:GetMuteResponse>\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
    }
    else {
        responseXml = 
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">\r\n"
            "  <s:Body>\r\n"
            "    <s:Fault>\r\n"
            "      <faultcode>s:Client</faultcode>\r\n"
            "      <faultstring>UPnPError</faultstring>\r\n"
            "    </s:Fault>\r\n"
            "  </s:Body>\r\n"
            "</s:Envelope>\r\n";
    }

    dlnaRenderer._server->send(200, "text/xml", responseXml);
}

#endif // ENABLE_DLNA
