// anytone-cli: headless codeplug automation (no GUI), same code paths as the desktop app.
//
//   anytone-cli read   <port> <out.atd>                      read the radio (radio data + settings) into a codeplug file
//   anytone-cli new    <out.atd>                             factory-default codeplug (for dry runs; prefer `read` for real radios)
//   anytone-cli build  <in.atd> <out.atd> [--clear-channels] [--channels f.csv] [--talkgroups f.csv] [--zones f.csv]
//                      [--scanlists f.csv] [--startup-zone-a NAME] [--startup-channel-a NAME] [--startup-zone-b NAME]
//                      [--startup-channel-b NAME] [--mem-zone-a NAME] [--mem-zone-b NAME] [--priority-zone-a NAME] [--priority-zone-b NAME]
//   scan list CSV: header "Scan List Name,Member,Member RX Frequency,Member TX Frequency", members/frequencies joined by '|'
//   (members are matched by name + RX + TX like zones, never by slot number, so channel slots can move freely)
//   anytone-cli dryrun <in.atd> [--dump image.bin]           encode the codeplug into an in-memory radio image, decode it back, print a summary
//   anytone-cli write  <port> <in.atd> --yes                 write radio data (NOT digital contacts, images)
//
// Safe workflow: read -> build -> dryrun -> write. `build` starts from a codeplug read from the radio so
// every setting you do not touch is written back unchanged.
#include <QCoreApplication>
#include <QFile>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <QDebug>
#include <QMap>
#include <QTextStream>
#define OUT QTextStream(stdout)
#include "device.h"
#include "csv.h"
#include "memory/optional_settings.h"

using namespace Anytone;

static const char *kModel = "ID878UV2", *kFw = "V101";

class MemDevice : public Device {
public:
    QByteArray image = QByteArray(0x8000000, char(0xff));
    QByteArray readMemoryAddress(int a, int l) override { return image.mid(a, l); }
    void writeMemoryAddress(int a, QByteArray d) override { image.replace(a, d.size(), d); }
    std::vector<QString> readDeviceInfo() override { return {QString(kModel), QString(kFw)}; }
};

static bool loadAtd(const QString &path){
    Memory::radio_model = RadioModel::D878UVII_FW400;
    Memory::init();
    Memory::initDigitalContacts();
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)){ qCritical() << "cannot open" << path; return false; }
    QXmlStreamReader xml(&f);
    Memory::loadData(xml);
    Memory::radio_model = RadioModel::D878UVII_FW400;
    if(xml.hasError()){ qCritical() << "XML error:" << xml.errorString(); return false; }
    return true;
}
static bool saveAtd(const QString &path){
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly | QIODevice::Truncate)){ qCritical() << "cannot write" << path; return false; }
    QXmlStreamWriter xml(&f);
    xml.setAutoFormatting(true);
    Memory::saveData(xml);
    return true;
}
static int usedChannels(){ int n = 0; for(Channel *c : Memory::channels) if(c->rx_frequency > 0) n++; return n; }
static int usedZones(){ int n = 0; for(Zone *z : Memory::zones) if(!z->name.isEmpty()) n++; return n; }
static void summary(){
    OUT << QString("channels: %1  zones: %2  talkgroups: %3\n").arg(usedChannels()).arg(usedZones()).arg(Memory::talkgroups.size());
    for(Zone *z : Memory::zones) if(!z->name.isEmpty())
        OUT << QString("  zone '%1': %2 channels\n").arg(z->name).arg(z->channels.size());
}
static QString arg(const QStringList &a, const QString &flag){
    int i = a.indexOf(flag);
    return (i >= 0 && i + 1 < a.size()) ? a.at(i + 1) : QString();
}


static QString csvField(QString v){ v = v.trimmed(); if(v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.mid(1, v.size() - 2); return v; }
static Channel *findChannel(const QString &name, const QString &rx, const QString &tx){
    for(Channel *c : Memory::channels)
        if(c->rx_frequency > 0 && c->name == name && c->getRxFrequencyString() == rx && c->getTxFrequencyString() == tx) return c;
    return nullptr;
}
// Build scan lists from a name-based CSV. Returns false on any unmatched member.
static bool importScanLists(const QString &path){
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)){ qCritical() << "cannot open" << path; return false; }
    const QStringList lines = QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts);
    ScanList *tmpl = nullptr;
    for(ScanList *sl : Memory::scanlists) if(sl->channels.size() > 0){ tmpl = sl; break; }
    for(ScanList *sl : Memory::scanlists){ sl->channels.clear(); sl->channel_member_idxs.clear(); sl->name.clear(); }
    int slot = 0; bool ok = true;
    for(int i = 1; i < lines.size(); i++){
        QStringList c = lines[i].trimmed().split(',');
        if(c.size() < 4) continue;
        if(slot >= Memory::scanlists.size()){ qCritical() << "too many scan lists"; return false; }
        ScanList *sl = Memory::scanlists.at(slot++);
        if(tmpl){ // keep timing/priority defaults of an existing list
            sl->scan_mode = tmpl->scan_mode; sl->lookback_time_a = tmpl->lookback_time_a; sl->lookback_time_b = tmpl->lookback_time_b;
            sl->dropout_delay_time = tmpl->dropout_delay_time; sl->dwell_time = tmpl->dwell_time;
        }
        sl->name = csvField(c[0]);
        const QStringList n = csvField(c[1]).split('|'), rx = csvField(c[2]).split('|'), tx = csvField(c[3]).split('|');
        for(int k = 0; k < n.size() && k < rx.size() && k < tx.size(); k++){
            Channel *ch = findChannel(n[k], rx[k], tx[k]);
            if(!ch){ qCritical().noquote() << "scan list" << sl->name << ": no channel" << n[k] << rx[k] << tx[k]; ok = false; continue; }
            sl->channels.push_back(ch);
            sl->channel_member_idxs.push_back(ch->id);
        }
    }
    return ok;
}
// The channel CSV importer keeps "Scan List" / "Receive Group List" as names but never links them, and the
// radio stores raw list indices (0xff = none). Resolve them here, by name.
static bool resolveChannelLists(){
    bool ok = true;
    for(Channel *ch : Memory::channels){
        if(ch->rx_frequency == 0) continue;
        const QString sn = ch->temp_scan_list_name.trimmed();
        if(sn.isEmpty() || sn == "Off" || sn == "None"){ ch->scan_list_idx = 0xff; ch->scanlist = nullptr; }
        else {
            ScanList *f = nullptr;
            for(ScanList *sl : Memory::scanlists) if(sl->name == sn){ f = sl; break; }
            if(!f){ qCritical().noquote() << "channel" << ch->name << ": unknown scan list" << sn; ok = false; continue; }
            ch->scan_list_idx = f->id; ch->scanlist = f;
        }
        const QString rn = ch->temp_receive_group_name.trimmed();
        if(rn.isEmpty() || rn == "None" || rn == "Off"){ ch->receive_group_call_list_idx = 0xff; ch->receive_group_list = nullptr; }
        else {
            ReceiveGroup *f = nullptr;
            for(ReceiveGroup *rg : Memory::receive_group_call_lists) if(rg->name == rn){ f = rg; break; }
            if(!f){ qCritical().noquote() << "channel" << ch->name << ": unknown receive group" << rn; ok = false; continue; }
            ch->receive_group_call_list_idx = f->id; ch->receive_group_list = f;
        }
    }
    return ok;
}
static int zoneIndex(const QString &name){
    for(int i = 0; i < Memory::zones.size(); i++) if(Memory::zones[i]->name == name) return i;
    return -1;
}
// Startup / memory / priority zone and channel settings by NAME. Channel is a member of the chosen zone.
static bool applySettings(const QStringList &a){
    OptionalSettings *o = Memory::optional_settings;
    bool ok = true;
    auto zoneOpt = [&](const QString &flag, uint8_t &dst){
        const QString n = arg(a, flag); if(n.isEmpty()) return;
        int z = zoneIndex(n); if(z < 0){ qCritical().noquote() << flag << ": unknown zone" << n; ok = false; return; }
        dst = z;
    };
    auto chanOpt = [&](const QString &flag, uint8_t zone_idx, uint8_t &dst){
        const QString n = arg(a, flag); if(n.isEmpty()) return;
        Zone *z = zone_idx < Memory::zones.size() ? Memory::zones[zone_idx] : nullptr;
        int k = -1;
        if(z) for(int i = 0; i < z->channels.size(); i++) if(z->channels[i]->name == n){ k = i; break; }
        if(k < 0){ qCritical().noquote() << flag << ": channel" << n << "is not a member of the selected zone"; ok = false; return; }
        dst = k;
    };
    zoneOpt("--startup-zone-a", o->startup_zone_a);   zoneOpt("--startup-zone-b", o->startup_zone_b);
    chanOpt("--startup-channel-a", o->startup_zone_a, o->startup_channel_a);
    chanOpt("--startup-channel-b", o->startup_zone_b, o->startup_channel_b);
    zoneOpt("--mem-zone-a", o->mem_zone_a);           zoneOpt("--mem-zone-b", o->mem_zone_b);
    zoneOpt("--priority-zone-a", o->priority_zone_a); zoneOpt("--priority-zone-b", o->priority_zone_b);
    if(!arg(a, "--startup-zone-a").isEmpty() || !arg(a, "--startup-zone-b").isEmpty()) o->default_startup_channel = 1;
    return ok;
}

int main(int argc, char **argv){
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments().mid(1);
    if(a.isEmpty()){ qCritical() << "usage: anytone-cli read|build|dryrun|write ... (see source header)"; return 2; }
    const QString cmd = a[0];

    if(cmd == "read" && a.size() >= 3){
        SerialDevice d;
        if(!d.connect(a[1])){ qCritical() << "cannot connect to" << a[1]; return 1; }
        const auto info = d.readDeviceInfo();
        if(info.size() < 2 || info[0] != kModel || info[1] != kFw){ qCritical() << "unsupported radio/firmware"; d.endProgMode(); return 1; }
        Memory::radio_model = RadioModel::D878UVII_FW400;
        d.readOtherData();
        d.endProgMode();
        summary();
        return saveAtd(a[2]) ? 0 : 1;
    }
    if(cmd == "new" && a.size() >= 2){
        Memory::radio_model = RadioModel::D878UVII_FW400;
        Memory::init(); Memory::initDigitalContacts(); Memory::setDefaults();
        return saveAtd(a[1]) ? 0 : 1;
    }
    if(cmd == "build" && a.size() >= 3){
        if(!loadAtd(a[1])) return 1;
        if(a.contains("--clear-channels")){
            for(Channel *c : Memory::channels) c->clear();
            for(Zone *z : Memory::zones){ z->name.clear(); z->channels.clear(); z->temp_member_channels.clear(); z->temp_member_channel_idxs.clear(); z->hide = false; }
        }
        // order matters: talkgroups -> channels -> zones (zones link to channels by name + frequencies)
        QMap<CsvList::ListType, QString> m;
        if(!arg(a, "--talkgroups").isEmpty()) m[CsvList::TalkGroups] = arg(a, "--talkgroups");
        if(!arg(a, "--channels").isEmpty())   m[CsvList::Channel] = arg(a, "--channels");
        if(!arg(a, "--zones").isEmpty())      m[CsvList::Zone] = arg(a, "--zones");
        CsvList csv(m);
        if(!csv.load()){ qCritical() << "CSV import failed"; return 1; }
        if(!arg(a, "--scanlists").isEmpty()){
            if(!importScanLists(arg(a, "--scanlists"))) return 1;
            Memory::linkReferences();
        }
        if(!arg(a, "--channels").isEmpty() && !resolveChannelLists()) return 1;
        if(!applySettings(a)) return 1;
        summary();
        return saveAtd(a[2]) ? 0 : 1;
    }
    if(cmd == "dryrun" && a.size() >= 2){
        if(!loadAtd(a[1])) return 1;
        const int ch = usedChannels(), zn = usedZones();
        MemDevice d;
        d.writeOtherData();
        if(!arg(a, "--dump").isEmpty()){
            QFile f(arg(a, "--dump"));
            if(f.open(QIODevice::WriteOnly)){ f.write(d.image); }
        }
        Memory::init(); Memory::initDigitalContacts();
        Memory::radio_model = RadioModel::D878UVII_FW400;
        d.readOtherData();
        OUT << "after encode+decode round trip:\n";
        summary();
        const bool ok = usedChannels() == ch && usedZones() == zn;
        OUT << (ok ? "OK: channel and zone counts survive the round trip\n" : "MISMATCH after round trip\n");
        return ok ? 0 : 1;
    }
    if(cmd == "write" && a.size() >= 3){
        if(!a.contains("--yes")){ qCritical() << "refusing to write without --yes"; return 2; }
        if(!loadAtd(a[2])) return 1;
        if(usedChannels() == 0){ qCritical() << "refusing: codeplug has no channels"; return 2; }
        SerialDevice d;
        if(!d.connect(a[1])){ qCritical() << "cannot connect to" << a[1]; return 1; }
        const auto info = d.readDeviceInfo();
        if(info.size() < 2 || info[0] != kModel || info[1] != kFw){ qCritical() << "unsupported radio/firmware"; d.endProgMode(); return 1; }
        d.writeOtherData();
        d.endProgMode();
        OUT << "write finished\n";
        return 0;
    }
    qCritical() << "bad arguments";
    return 2;
}
