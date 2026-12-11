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
    /* access */              { "ZUGANG", "ACCESS" },
    /* transmit */            { "Senden", "Transmit" },
    /* quality */             { "Qualität (kbps)", "Quality (kbps)" },
    /* mode */                { "Modus", "Mode" },
    /* local */               { "Lokal", "Local" },
    /* internet */            { "Internet", "Internet" },
    /* network */             { "Netzwerk", "Network" },
    /* automatic */           { "Automatisch", "Automatic" },
    /* noneFound */           { "keins gefunden", "none found" },
    /* notConnected */        { "nicht verbunden", "not connected" },
    /* port */                { "Port", "Port" },
    /* relay */               { "Relay", "Relay" },
    /* relayHint */           { "Adresse oder Connect-Code", "Address or connect code" },
    /* password */            { "Passwort", "Password" },
    /* optional */            { "optional", "optional" },
    /* copyLink */            { "Link kopieren", "Copy link" },
    /* copied */              { "Kopiert", "Copied" },
    /* open */                { "Öffnen", "Open" },
    /* saveQr */              { "QR speichern", "Save QR" },
    /* saveQrTitle */         { "QR-Code speichern", "Save QR code" },
    /* newLink */             { "Neuer Link", "New link" },
    /* newLinkTitle */        { "Neuen Link erstellen?", "Create a new link?" },
    /* newLinkText */         { "Telefone mit dem bisherigen Link oder QR-Code empfangen diese Spur nicht mehr.",
                                "Phones using the current link or QR code will no longer receive this track." },
    /* cancel */              { "Abbrechen", "Cancel" },
    /* listeners */           { "Hörer", "Listeners" },
    /* connectingListeners */ { "%d verbinden", "%d connecting" },
    /* notTransmitting */     { "Nicht auf Sendung", "Not transmitting" },
    /* connectingRelay */     { "Verbinde mit Relay …", "Connecting to relay …" },
    /* ready */               { "Bereit", "Ready" },
    /* live */                { "Live", "Live" },
    /* replaced */            { "Link in anderer Instanz aktiv – Neuer Link", "Link used by another instance – New link" },
    /* noNetwork */           { "Kein Netzwerk", "No network" },
    /* startingServer */      { "Starte Server …", "Starting server …" },
    /* portsInUse */          { "Port belegt – anderen Port wählen", "Port in use – choose another port" },
    /* enterRelay */          { "Relay-Adresse eingeben", "Enter the relay address" },
    /* wrongPassword */       { "Falsches Passwort", "Wrong password" },
    /* pluginOutdated */      { "Plugin veraltet – bitte aktualisieren", "Plugin outdated – please update" },
    /* relayOutdated */       { "Relay veraltet – Betreiber muss aktualisieren", "Relay outdated – ask its owner to update" },
    /* invalidKey */          { "Ungültiger Schlüssel – Neuer Link", "Invalid key – New link" },
    /* refused */             { "Relay lehnt Verbindung ab", "Relay refused the connection" },
    /* developedBy */         { "entwickelt von", "developed by" },
    /* preset */              { "PRESET", "PRESET" },
    /* noPreset */            { "– kein Preset –", "– no preset –" },
    /* modified */            { "geändert", "modified" },
    /* save */                { "Speichern", "Save" },
    /* remove */              { "Löschen", "Delete" },
    /* exportPreset */        { "Export", "Export" },
    /* importPreset */        { "Import", "Import" },
    /* savePresetTitle */     { "Preset speichern", "Save preset" },
    /* presetName */          { "Name", "Name" },
    /* replaceTitle */        { "Preset ersetzen?", "Replace preset?" },
    /* replaceText */         { "Das Preset „%s“ enthält einen anderen Link. Wenn du es ersetzt, ist dieser Link nur noch in anderen Presets oder Projekten gespeichert.",
                                "The preset \"%s\" holds a different link. If you replace it, that link is only kept in other presets or projects." },
    /* replace */             { "Ersetzen", "Replace" },
    /* loadTitle */           { "Preset laden?", "Load preset?" },
    /* loadText */            { "Diese Spur sendet dann auf dem Link aus „%s“. Der bisherige Link dieser Spur funktioniert nicht mehr.",
                                "This track then streams on the link from \"%s\". The track's current link stops working." },
    /* loadUnsaved */         { "Der bisherige Link ist in keinem Preset gespeichert und geht verloren.",
                                "The current link is not saved in any preset and will be lost." },
    /* load */                { "Laden", "Load" },
    /* deleteTitle */         { "Preset löschen?", "Delete preset?" },
    /* deleteText */          { "„%s“ wird in den Papierkorb gelegt.", "\"%s\" will be moved to the trash." },
    /* importFailed */        { "Diese Datei ist kein AudioTrackCast-Preset.", "This file is not an AudioTrackCast preset." },
    /* saveFailed */          { "Das Preset konnte nicht gespeichert werden.", "The preset could not be saved." },
    /* addressChangedTitle */ { "Netzwerkadresse geändert", "Network address changed" },
    /* addressChangedText */  { "Der Link dieses Presets nutzte %1, dieser Computer hat jetzt %2. Gedruckte QR-Codes zeigen auf die alte Adresse. Abhilfe: feste IP-Adresse im Router (DHCP-Reservierung) oder Netzwerk wählen.",
                                "This preset's link used %1; this computer now has %2. Printed QR codes point to the old address. Fix: a fixed IP address in the router (DHCP reservation), or choose the network." },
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
