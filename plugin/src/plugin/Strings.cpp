// SPDX-License-Identifier: AGPL-3.0-or-later
// This file is UTF-8; texts are read with juce::String::fromUTF8.
#include "Strings.h"

#include <array>

namespace ui
{
namespace
{
constexpr size_t numLanguages = 2;
using Row = std::array<const char*, numLanguages>;

// Columns: German, English.
const std::array<Row, (size_t) Text::count> table { {
    /* level */               { "PEGEL", "LEVEL" },
    /* stream */              { "STREAM", "STREAM" },
    /* connection */          { "VERBINDUNG", "CONNECTION" },
    /* access */              { "FREIGABE", "SHARE" },
    /* transmit */            { "Übertragung", "Broadcast" },
    /* quality */             { "Bitrate (kbit/s)", "Bitrate (kbps)" },
    /* mode */                { "Modus", "Mode" },
    /* local */               { "Lokales Netz", "Local network" },
    /* internet */            { "Internet", "Internet" },
    /* network */             { "Netzwerk", "Network" },
    /* automatic */           { "Automatisch", "Automatic" },
    /* noneFound */           { "keines gefunden", "none found" },
    /* notConnected */        { "nicht verbunden", "not connected" },
    /* port */                { "Port", "Port" },
    /* relay */               { "Relay-Server", "Relay server" },
    /* relayHint */           { "Adresse oder Connect-Code", "Address or connect code" },
    /* password */            { "Passwort", "Password" },
    /* optional */            { "optional", "optional" },
    /* copyLink */            { "Link kopieren", "Copy link" },
    /* copied */              { "Kopiert", "Copied" },
    /* open */                { "Im Browser öffnen", "Open in browser" },
    /* saveQr */              { "QR-Code speichern", "Save QR code" },
    /* saveQrTitle */         { "QR-Code speichern", "Save QR code" },
    /* newLink */             { "Neuen Link erzeugen", "Generate new link" },
    /* newLinkTitle */        { "Neuen Link erzeugen?", "Generate a new link?" },
    /* newLinkText */         { "Geräte mit dem bisherigen Link oder QR-Code empfangen diese Spur nicht mehr.",
                                "Devices using the current link or QR code will no longer receive this track." },
    /* cancel */              { "Abbrechen", "Cancel" },
    /* listeners */           { "Zuhörer", "Listeners" },
    /* connectingListeners */ { "%d verbinden sich", "%d connecting" },
    /* notTransmitting */     { "Nicht auf Sendung", "Off air" },
    /* connectingRelay */     { "Verbindung zum Relay wird hergestellt …", "Connecting to relay …" },
    /* ready */               { "Bereit", "Ready" },
    /* live */                { "Live", "Live" },
    /* replaced */            { "Link in einer anderen Instanz aktiv – neuen Link erzeugen", "Link in use by another instance – generate a new link" },
    /* noNetwork */           { "Keine Netzwerkverbindung", "No network connection" },
    /* startingServer */      { "Server wird gestartet …", "Starting server …" },
    /* portsInUse */          { "Port belegt – bitte anderen Port wählen", "Port in use – choose a different port" },
    /* enterRelay */          { "Bitte Relay-Adresse eingeben", "Enter the relay address" },
    /* wrongPassword */       { "Passwort ungültig", "Incorrect password" },
    /* pluginOutdated */      { "Plugin-Version veraltet – bitte aktualisieren", "Plugin out of date – please update" },
    /* relayOutdated */       { "Relay-Version veraltet – bitte Betreiber kontaktieren", "Relay out of date – contact the relay operator" },
    /* invalidKey */          { "Ungültiger Schlüssel – neuen Link erzeugen", "Invalid key – generate a new link" },
    /* refused */             { "Verbindung vom Relay abgelehnt", "Connection refused by relay" },
    /* developedBy */         { "entwickelt von", "developed by" },
    /* preset */              { "PRESET", "PRESET" },
    /* noPreset */            { "– kein Preset –", "– no preset –" },
    /* modified */            { "geändert", "modified" },
    /* save */                { "Speichern", "Save" },
    /* remove */              { "Löschen", "Delete" },
    /* exportPreset */        { "Exportieren …", "Export …" },
    /* importPreset */        { "Importieren …", "Import …" },
    /* savePresetTitle */     { "Preset speichern", "Save preset" },
    /* presetName */          { "Preset-Name", "Preset name" },
    /* replaceTitle */        { "Preset ersetzen?", "Replace preset?" },
    /* replaceText */         { "Das Preset „%s“ enthält einen anderen Link. Wenn Sie es ersetzen, bleibt dieser Link nur in anderen Presets oder Projekten erhalten.",
                                "The preset \"%s\" contains a different link. If you replace it, that link remains only in other presets or projects." },
    /* replace */             { "Ersetzen", "Replace" },
    /* loadTitle */           { "Preset laden?", "Load preset?" },
    /* loadText */            { "Diese Spur sendet anschließend über den Link aus „%s“. Der bisherige Link dieser Spur wird ungültig.",
                                "This track will then stream on the link from \"%s\". The track's current link will stop working." },
    /* loadUnsaved */         { "Der bisherige Link ist in keinem Preset gespeichert und geht verloren.",
                                "The current link is not saved in any preset and will be lost." },
    /* load */                { "Laden", "Load" },
    /* deleteTitle */         { "Preset löschen?", "Delete preset?" },
    /* deleteText */          { "„%s“ wird in den Papierkorb verschoben.", "\"%s\" will be moved to the Trash." },
    /* importFailed */        { "Diese Datei ist kein gültiges AudioTrackCast-Preset.", "This file is not a valid AudioTrackCast preset." },
    /* saveFailed */          { "Das Preset konnte nicht gespeichert werden.", "The preset could not be saved." },
    /* addressChangedTitle */ { "Netzwerkadresse geändert", "Network address changed" },
    /* addressChangedText */  { "Der Link dieses Presets verwendet %1, dieser Computer hat jetzt die Adresse %2. Bereits gedruckte QR-Codes verweisen auf die alte Adresse. Abhilfe: im Router eine feste IP-Adresse vergeben (DHCP-Reservierung) oder das Netzwerk manuell wählen.",
                                "This preset's link uses %1, but this computer now has %2. Printed QR codes point to the old address. To fix this, assign a fixed IP address in the router (DHCP reservation) or select the network manually." },
    /* creditProject */       { "Entwickelt für ORCHESTRATING SMARTPHONES.", "Made for ORCHESTRATING SMARTPHONES." },
    /* creditFunding */       { "Gefördert durch das Kulturamt der Stadt Köln.", "Funded by the Cultural Office of Cologne." },
} };

constexpr const char* settingsKey = "language";
} // namespace

const std::vector<LanguageInfo>& languages()
{
    static const std::vector<LanguageInfo> list { { "de", "DE" }, { "en", "EN" } };
    return list;
}

Language& Language::get()
{
    return *getInstance();
}

juce::PropertiesFile::Options Language::options() const
{
    juce::PropertiesFile::Options o;
    o.applicationName = "AudioTrackCast";
    o.filenameSuffix = ".settings";
    o.folderName = "CYLVESTER";
    o.osxLibrarySubFolder = "Application Support";
    return o;
}

Language::Language()
{
    juce::PropertiesFile settings (options());
    const auto code = settings.getValue (settingsKey, "de");
    for (size_t i = 0; i < languages().size(); ++i)
        if (code == languages()[i].code)
            current = (int) i;
}

void Language::set (int languageIndex, bool remember)
{
    if (languageIndex == current || languageIndex < 0 || languageIndex >= (int) languages().size())
        return;
    current = languageIndex;
    if (remember)
    {
        juce::PropertiesFile settings (options());
        settings.setValue (settingsKey, languages()[(size_t) current].code);
        settings.saveIfNeeded();
    }
    sendChangeMessage();
}

juce::String tr (Text text)
{
    static_assert (numLanguages > 0);
    const auto& row = table[(size_t) text];
    const auto column = (size_t) juce::jlimit (0, (int) numLanguages - 1, Language::get().index());
    return juce::String::fromUTF8 (row[column]);
}
} // namespace ui
