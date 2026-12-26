// Zapis i wczytywanie stanu gry (~/.config/operator/save.json). Autozapis co minutę i przy wyjściu.

#include "game/game.h"
#include <GLFW/glfw3.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <json.hpp>

using json = nlohmann::json;

namespace {
json v3j(vec3 v) { return json::array({v.x, v.y, v.z}); }
vec3 jv3(const json& j) { return vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()); }
json v2j(vec2 v) { return json::array({v.x, v.y}); }
vec2 jv2(const json& j) { return vec2(j[0].get<float>(), j[1].get<float>()); }
}  // namespace

bool Game::saveGame(bool silent) {
  if (!opt_.shotPath.empty() && !opt_.loadSave && !std::getenv("ERA_SAVE")) return false;   // zrzuty testowe nie nadpisują zapisu gracza
  if (!started_ || state_ == State::Intro || !map_.base.valid) return false;
  // zapis bazy z pól gry: na chwilę przełączamy aktywną stację na bazę (potem z powrotem)
  int prevActive = activeStation_, hr = holdRope_, he = holdEnd_;
  float ht = hoistT_;
  if (prevActive >= 0) activateStation(-1, true);
  json j;
  j["version"] = 1;
  j["clock"] = {{"minutes", clock_.minutes}, {"speed", clock_.speed}};
  j["money"] = money_;
  {
    json ln = json::array(), cp = json::array();
    for (auto& l : loans_)
      ln.push_back({{"left", l.left}, {"pay", l.payment}, {"rate", l.rate}, {"months", l.monthsLeft}, {"taken", l.taken}, {"start", l.start}});
    for (auto& c : campaigns_) cp.push_back({{"id", c.id}, {"end", c.end}});
    j["loans"] = ln;
    j["campaigns"] = cp;
    j["awareness"] = awareness_;
    j["office"] = {{"level", office_}, {"next", officeNext_}, {"start", officeStart_}, {"done", officeDone_}};
    json tn = json::array(), nw = json::array();
    for (auto& t : tenants_)
      tn.push_back({{"site", t.site}, {"op", t.op}, {"slot", t.slot}, {"state", t.state}, {"until", t.until}, {"arrive", t.arrive}, {"done", t.done},
                    {"rent", t.rent}, {"fee", t.fee}});
    for (auto& n : news_) nw.push_back({{"t", n.t}, {"title", n.title}, {"body", n.body}, {"read", n.read}});
    j["tenants"] = tn;
    j["news"] = nw;
    j["newsSeen"] = newsSeen_;
    j["nextOffer"] = nextOffer_;
    j["core"] = {{"plan", corePlan_}, {"next", coreNext_}, {"at", coreSwitchAt_}, {"warned", coreWarned_}, {"linkWarned", linkWarned_}};
    {
      json cr = json::array();
      for (auto& q : coloReqs_) cr.push_back({{"rival", q.rival}, {"at", q.answerAt}, {"rent", q.rent}});
      j["coloReqs"] = cr;
    }
    j["prepaid"] = {{"state", prepaidState_}, {"at", prepaidAt_}, {"subs", prepaidF_}, {"price", prepaidPrice_}};
    if (!ftth_.empty()) {   // sieci światłowodowe do domów i oferta
      json nets = json::array(), packs = json::array();
      auto r2 = [](float v) { return std::round(v * 100) / 100; };
      for (auto& n : ftth_) {
        json br = json::array(), hs = json::array();
        for (auto& f : n.br) {
          json p = json::array();
          for (auto& q : f.path) p.push_back({r2(q.p.x), r2(q.p.y), r2(q.p.z), q.k, q.m});
          br.push_back({{"to", f.to}, {"since", f.since}, {"path", p}});
        }
        for (auto& h : n.homes) {
          json o = {r2(h.p.x), r2(h.p.y), r2(h.p.z), r2(h.out.x), r2(h.out.z), h.br, h.pt, h.units, h.subs, h.wait, h.at, h.drop ? 1 : 0, h.asked};
          if (h.others())
            for (int k = 0; k < 8; k++) o.push_back(k < 4 ? h.ws[k] : h.ww[k - 4]);
          hs.push_back(o);
        }
        nets.push_back({{"id", n.id}, {"town", n.town}, {"from", n.from}, {"br", br}, {"homes", hs}, {"hours", n.hours}, {"done", n.done}, {"fee", n.fee}, {"acc", n.acc},
                        {"muffs", n.muffs}, {"since", n.since}, {"wacc", {n.wacc[0], n.wacc[1], n.wacc[2], n.wacc[3]}}});
      }
      for (auto& p : ftthPacks_) packs.push_back({p.mbps, p.price});
      j["ftth"] = {{"nets", nets}, {"packs", packs}, {"auto", ftthAuto_}, {"lost", ftthLost_}, {"box", ftthBox_}, {"hurtPrice", hurtPrice_}};
      for (auto& h : hurt_) j["ftth"]["hurt"].push_back({h.state, h.rate, h.ask, h.at, h.until, h.asked ? 1 : 0, h.ending ? 1 : 0});
    }
    {   // operator: nazwa, era startu i modele sprzętu startowego z garażu (zależą od ery)
      json kit = json::object();
      const auto& SD = map_.base.station.devices;
      for (size_t i = 0; i < baseDeviceCount_ && i < SD.size(); i++)
        if (SD[i].category == "antenna" || SD[i].category == "rru") kit[SD[i].id] = SD[i].model;
      j["map"] = mapId_;
      j["operator"] = {{"name", opName_}, {"era", era_}, {"kit", kit}, {"solo", noRivals_}};
      json bz = json::array();   // łącza dla firm
      for (auto& b : biz_)
        bz.push_back({{"id", b.id}, {"firm", b.firm}, {"town", b.town}, {"from", b.from}, {"model", b.model}, {"p", {b.p.x, b.p.y, b.p.z}}, {"out", {b.out.x, b.out.z}},
                      {"h", {b.wall, b.roof, b.mast, b.drop}}, {"mbps", b.mbps}, {"price", b.price}, {"fee", b.fee}, {"months", b.months}, {"state", b.state},
                      {"t", {b.until, b.due, b.ready, b.since}}, {"self", b.self}, {"late", b.late}, {"near", b.near}, {"far", b.far}, {"off", b.off}, {"down", b.down}, {"step", {b.ns, b.np, b.fs, b.fp}}});
      j["biz"] = {{"seq", bizSeq_}, {"links", bz}};
    }
    {
      json sf = json::array(), cd = json::array(), jb = json::array();
      for (auto& w : staff_) sf.push_back({{"name", w.name}, {"lv", w.level}, {"wage", w.wage}, {"hired", w.hired}});
      for (auto& w : candidates_) cd.push_back({{"name", w.name}, {"lv", w.level}, {"wage", w.wage}});
      for (auto& q : jobs_) {
        json st = json::array();
        for (auto& x : q.steps) st.push_back({{"k", x.kind}, {"dev", x.dev}, {"sec", x.sector}, {"h", x.hours}});
        jb.push_back({{"site", q.site}, {"steps", st}, {"cargo", q.cargo}, {"crew", q.crew}, {"step", q.step}, {"work", q.work},
                      {"state", q.state}, {"arrive", q.arrive}, {"mounted", q.mounted}, {"cables", q.cables}, {"notes", q.notes}});
      }
      j["staff"] = {{"workers", sf}, {"cands", cd}, {"candMonth", candMonth_}, {"jobs", jb}, {"wire", jobWire_}};
    }
  }
  {
    json led = json::array();
    for (auto& l : ledger_) led.push_back({{"t", l.minutes}, {"txt", l.text}, {"amt", l.amount}});
    json plots = json::array();
    for (auto& p : leasedPlots_) plots.push_back({{"id", p.id}, {"rent", p.rent}, {"since", p.since}});
    j["eco"] = {{"clients", clientsF_}, {"firstOnAir", firstOnAir_}, {"lastDay", lastDay_}, {"mi", monthIncome_}, {"mc", monthCost_},
                {"ledger", led}, {"plots", plots}};
  }
  j["env"] = {{"cloud", env_.cloud}, {"precip", env_.precip}, {"tc", env_.targetCloud}, {"tp", env_.targetPrecip}, {"to", env_.tempOffset},
              {"next", env_.nextChange}, {"rng", env_.rng}, {"snow", env_.snowCover}, {"wet", env_.wet}, {"flash", env_.flashlight}};
  j["mode"] = mode_ == Mode::Walk ? "walk" : "operator";
  // na drabinie zapisujemy pozycję u jej dołu
  vec3 wp = climbing_ ? map_.base.station.ladderBottom : bizLadder_ >= 0 && bizLadder_ < int(biz_.size()) ? bizLadderFoot(biz_[size_t(bizLadder_)]) : walk_.pos;
  j["walk"] = {{"pos", v3j(wp)}, {"yaw", walk_.yaw}, {"pitch", walk_.pitch}};
  j["op"] = {{"target", v3j(op_.tTarget)}, {"yaw", op_.tYaw}, {"pitch", op_.tPitch}, {"dist", op_.tDistance}};
  j["base"] = {{"door", doorOpen_}, {"rack", rackOpen_}, {"cab", cabOpen_}, {"shovel", hasShovel_}, {"tool", tool_}};
  json holes = json::array();
  for (auto& h : holes_)
    holes.push_back({{"a", v2j(h.a)}, {"b", v2j(h.b)}, {"r", h.radius}, {"d", h.depth}, {"m", v2j(h.mound)}, {"mh", h.moundH}, {"mr", h.moundR}});
  j["holes"] = holes;
  auto ropesJson = [&](const std::vector<Rope>& list) {
  json ropes = json::array();
  for (size_t i = 0; i < list.size(); i++) {
    const Rope& r = list[i];
    auto endj = [&](const RopeEnd& e) {
      int att = e.att == 1 ? 0 : e.att;   // koniec trzymany w ręce zapisujemy jako wolny
      return json{{"att", att}, {"port", e.port}};
    };
    json pts = json::array();
    for (auto& p : r.p) {
      pts.push_back(p.x);
      pts.push_back(p.y);
      pts.push_back(p.z);
    }
    ropes.push_back({{"type", r.type}, {"color", r.color}, {"seg", r.seg}, {"max", r.maxNodes}, {"long", r.longCable}, {"routed", r.routed},
                     {"fitted", r.fitted}, {"lane", r.lane}, {"a", endj(r.a)}, {"b", endj(r.b)}, {"p", pts}});
    if (!r.buried.empty()) {
      json bur = json::array();
      for (size_t k = 0; k < r.buried.size(); k++)
        if (r.buried[k]) bur.push_back(int(k));
      ropes.back()["bur"] = bur;
    }
  }
  return ropes;
  };
  j["ropes"] = ropesJson(ropes_);
  {
    json sm = json::object(), tm = json::object();
    const auto& SL = map_.base.station.slots;
    for (size_t i = 0; i < SL.size() && i < slotDevice_.size(); i++) {
      sm[SL[i].id] = slotDevice_[i];
      if (i < slotTilt_.size()) tm[SL[i].id] = slotTilt_[i];
    }
    j["slotMap"] = sm;
    j["tiltMap"] = tm;
  }
  json items = json::array();
  for (auto& [id, pos] : floorItems_) items.push_back({{"id", id}, {"pos", v3j(pos)}});
  // niesiony karton odkładamy pod nogi
  if (!carrying_.empty()) {
    vec3 p = wp;
    p.y = wq_.groundHeight(p.x, p.z, p.y + 0.3f);
    items.push_back({{"id", carrying_}, {"pos", v3j(p)}});
  }
  j["items"] = items;
  j["hoist"] = {{"t", hoistTarget_}, {"item", hoistItem_}};
  json dl = json::array();
  for (auto& d : deliveries_) dl.push_back({{"model", d.model}, {"t", d.t}, {"site", d.site}});
  j["deliveries"] = dl;
  // dokupione urządzenia (kopie wzorców ant1 / rru1)
  json extra = json::array();
  const auto& S = map_.base.station;
  for (size_t i = baseDeviceCount_; i < S.devices.size(); i++)
    extra.push_back({{"id", S.devices[i].id}, {"cat", S.devices[i].category}, {"model", S.devices[i].model}});
  // przesyłki w busie kuriera trafiają od razu na plac
  for (auto& id : courierCargo_) {
    vec3 p = S.van.valid ? S.van.drop : S.hoistBottom;
    items.push_back({{"id", id}, {"pos", v3j(p)}});
  }
  j["items"] = items;
  {
    json au = json::array();
    for (auto& a : auctions_)
      au.push_back({{"id", a.id}, {"bid", a.bid}, {"state", a.state}, {"paid", a.paid}, {"payBy", a.payBy}, {"reviewed", a.reviewed}, {"block", a.block}});
    json mb = json::array();
    for (auto& m : inbox_) mb.push_back({{"t", m.t}, {"from", m.from}, {"title", m.title}, {"body", m.body}, {"read", m.read}});
    json sp = json::array();
    for (auto& [lic, q] : spectrum_) sp.push_back({{"lic", lic}, {"mhz", q.mhz}, {"q", q.quality}, {"range", q.range}});
    j["market"] = {{"licences", licences_}, {"spectrum", sp}, {"split900", {split900_.umts, split900_.lte, split900New_.umts, split900New_.lte, split900At_}}, {"auctions", au}, {"inbox", mb}, {"announced", announcedModels_}};
    j["van"] = {{"pos", v3j(ourVan_.pos)}, {"yaw", ourVan_.yaw}, {"slide", ourVan_.tSlide}, {"rear", ourVan_.tRear}};
    json mc = json::array();
    for (auto& [k, d] : deform_.pts) mc.push_back({k, d});
    json rs = json::array();
    for (auto& r : ruts_) {
      json pts = json::array();
      for (auto& p : r) pts.push_back({p.x, p.y, p.z, p.w});
      rs.push_back(pts);
    }
    j["mud"] = {{"cells", mc}, {"ruts", rs}, {"hour", lastMudHour_}, {"soil", true}};
  }
  {
    // stacje na działkach, radiolinie, PEM
    json st = json::array();
    auto sec = [](const SiteSector& c) { return json{{"ant", c.ant}, {"rru", c.rru}, {"rru2", c.rru2}, {"tilt", c.tilt}}; };
    for (auto& s : sites_) {
      json a = json::array(), b = json::array();
      for (int k = 0; k < 3; k++) {
        a.push_back(sec(s.sec[k]));
        b.push_back(sec(s.plan[k]));
      }
      json sj = {{"id", s.id}, {"plot", s.plotId}, {"tower", s.tower}, {"pos", v3j(s.pos)}, {"rot", s.rot}, {"b0", s.buildStart},
                 {"b1", s.buildEnd}, {"built", s.built}, {"sec", a}, {"plan", b}, {"inst", s.installEnd}, {"link", s.link},
                 {"linkTo", s.linkTo}, {"planLink", s.planLink}, {"planLinkTo", s.planLinkTo}, {"link2", s.link2}, {"linkTo2", s.linkTo2}, {"planLink2", s.planLink2}, {"planLinkTo2", s.planLinkTo2}, {"gate", s.gateOpen},
                 {"inst0", s.installStart}, {"farDone", s.farDone}, {"off", s.off}, {"crewFit", s.crewFit}, {"crewWire", s.crewWire},
                 {"rival", s.rival}, {"coloRent", s.coloRent}};
      for (auto [f, key] : {std::pair{&s.fib, "fib"}, std::pair{&s.fibNew, "fibNew"}}) {
        if (f->path.empty()) continue;
        json p = json::array();
        for (auto& q : f->path) p.push_back({std::round(q.p.x * 100) / 100, std::round(q.p.y * 100) / 100, std::round(q.p.z * 100) / 100, q.k});
        sj[key] = {{"model", f->model}, {"to", f->to}, {"done", f->done}, {"since", f->since}, {"path", p}};
      }
      if (s.station) {
        json sm = json::object(), tm = json::object();
        const auto& SL = s.store.st.slots;
        for (size_t i = 0; i < SL.size() && i < s.store.slotDevice.size(); i++) {
          sm[SL[i].id] = s.store.slotDevice[i];
          if (i < s.store.slotTilt.size()) tm[SL[i].id] = s.store.slotTilt[i];
        }
        sj["station"] = {{"ropes", ropesJson(s.store.ropes)}, {"slotMap", sm}, {"tiltMap", tm}, {"cab", s.store.cabOpen},
                         {"hoist", s.store.hoistT}, {"hoistItem", s.store.hoistItem}};
      }
      st.push_back(sj);
    }
    json pc = json::array();
    for (auto& c : pem_) pc.push_back({{"site", c.site}, {"visit", c.state == 1 ? clock_.minutes : c.visit}, {"visits", c.visits}, {"no", c.no}});
    json ok = json::object();
    for (auto& [k, v] : pemOk_) ok[k] = v;
    j["sites"] = st;
    json vc = json::array();
    for (auto& [id, l] : vanCargo_) vc.push_back({{"id", id}, {"l", v3j(l)}});
    j["vanCargo"] = vc;
    j["pem"] = {{"cases", pc}, {"ok", ok}, {"cut", pemCut_}, {"seq", pemSeq_}};
  }
  j["extraDevices"] = extra;
  j["tutorial"] = {{"on", tutOn_}, {"step", tutStep_}, {"hidden", tutHidden_}};
  if (prevActive >= 0) {
    activateStation(prevActive, true);
    holdRope_ = hr;
    holdEnd_ = he;
    hoistT_ = ht;
  }
  std::string tmp = savePath() + ".tmp";
  {
    std::ofstream f(tmp);
    if (!f) return false;
    f << j.dump();
  }
  std::error_code ec;
  std::filesystem::rename(tmp, savePath(), ec);
  if (ec) return false;
  if (!silent) toast("Gra zapisana");
  return true;
}

bool Game::loadGame() {
  std::string txt;
  if (!core::readFile(savePath(), txt)) return false;
  json j;
  try {
    j = json::parse(txt);
  } catch (...) {
    toast("Plik zapisu jest uszkodzony");
    return false;
  }
  try {
    if (activeStation_ >= 0) activateStation(-1, true);   // wczytujemy do pól gry stan bazy
    auto& S = map_.base.station;
    // świeży start bez intro
    started_ = true;
    clock_ = GameClock();
    clock_.minutes = j["clock"].value("minutes", clock_.minutes);
    clock_.speed = j["clock"].value("speed", 1);
    money_ = j.value("money", 1000000.0);
    loans_.clear();
    for (auto& l : j.value("loans", json::array()))
      loans_.push_back({l["left"].get<double>(), l["pay"].get<double>(), l["rate"].get<float>(), l["months"].get<int>(), l["taken"].get<double>(),
                        l.value("start", 0.0)});
    campaigns_.clear();
    for (auto& c : j.value("campaigns", json::array())) campaigns_.push_back({c["id"].get<std::string>(), c["end"].get<double>()});
    awareness_ = j.value("awareness", 0.f);
    {
      const json o = j.value("office", json::object());
      const int top = int(map_.base.offices.size());
      office_ = std::clamp(o.value("level", 0), 0, top);
      officeNext_ = std::clamp(o.value("next", 0), 0, top);
      officeStart_ = o.value("start", 0.0);
      officeDone_ = o.value("done", 0.0);
      applyOffice();
    }
    tenants_.clear();
    for (auto& t : j.value("tenants", json::array())) {
      Tenant o;
      o.site = t["site"];
      o.op = t["op"];
      o.slot = t["slot"];
      o.state = t["state"];
      o.until = t["until"];
      o.arrive = t["arrive"];
      o.done = t["done"];
      o.rent = t["rent"];
      o.fee = t["fee"];
      tenants_.push_back(o);
    }
    news_.clear();
    for (auto& n : j.value("news", json::array())) news_.push_back({n["t"].get<double>(), n["title"], n["body"], n.value("read", false)});
    newsSeen_ = j.value("newsSeen", std::set<std::string>{});
    nextOffer_ = j.value("nextOffer", -1.0);
    coloReqs_.clear();
    for (auto& q : j.value("coloReqs", json::array())) coloReqs_.push_back({q["rival"].get<int>(), q["at"].get<double>(), q["rent"].get<float>()});
    prepaidState_ = 0;
    prepaidAt_ = 0;
    prepaidF_ = 0;
    prepaidPrice_ = 1;
    staff_.clear();
    candidates_.clear();
    jobs_.clear();
    candMonth_ = -1;
    staffClock_ = -1;
    if (j.contains("staff")) {
      auto& sj = j["staff"];
      for (auto& w : sj.value("workers", json::array())) staff_.push_back({w["name"], w["lv"].get<int>(), w["wage"].get<float>(), w.value("hired", 0.0)});
      for (auto& w : sj.value("cands", json::array())) candidates_.push_back({w["name"], w["lv"].get<int>(), w["wage"].get<float>(), 0.0});
      candMonth_ = sj.value("candMonth", -1);
      jobWire_ = sj.value("wire", true);
      for (auto& q : sj.value("jobs", json::array())) {
        StaffJob o;
        o.site = q["site"];
        for (auto& x : q["steps"]) o.steps.push_back({x["k"].get<int>(), x["dev"], x["sec"].get<int>(), x["h"].get<float>()});
        o.cargo = q.value("cargo", std::vector<std::string>{});
        o.crew = q.value("crew", std::vector<int>{});
        o.step = q.value("step", size_t(0));
        o.work = q.value("work", 0.f);
        o.state = q.value("state", 0);
        o.arrive = q.value("arrive", 0.0);
        o.mounted = q.value("mounted", 0);
        o.cables = q.value("cables", 0);
        o.notes = q.value("notes", std::string());
        jobs_.push_back(o);
      }
      if (!staff_.empty()) LOG("Kadry: monterów %zu, zleceń w toku %zu", staff_.size(), jobs_.size());
    }
    ftth_.clear();
    ftthRev_++;
    ftthPlanKey_.clear();
    ftthTown_ = -1;
    for (auto& p : ftthPacks_) p = {};
    ftthAuto_ = true, ftthLost_ = 0, ftthBox_ = false, hurtPrice_ = 0, ofertaTab_ = 0;
    for (auto& h : hurt_) h = {};
    if (j.contains("ftth")) {
      const auto& q = j["ftth"];
      for (auto& e : q["nets"]) {
        FtthNet n;
        n.id = e["id"], n.town = e["town"], n.from = e["from"], n.hours = e["hours"], n.done = e["done"], n.fee = e["fee"], n.acc = e.value("acc", 0.f);
        n.muffs = e["muffs"], n.since = e["since"];
        for (auto& b : e["br"]) {
          Fiber f;
          f.to = b["to"];
          for (auto& p : b["path"]) f.path.push_back({vec3(p[0].get<float>(), p[1].get<float>(), p[2].get<float>()), p[3].get<int>(), p[4].get<int>()});
          n.br.push_back(f);
        }
        for (auto& h : e["homes"]) {
          FtthHome o;
          o.p = vec3(h[0].get<float>(), h[1].get<float>(), h[2].get<float>()), o.out = vec3(h[3].get<float>(), 0, h[4].get<float>());
          o.br = h[5], o.pt = h[6], o.units = h[7], o.subs = h[8], o.wait = h[9], o.at = h[10], o.drop = h[11].get<int>() != 0, o.asked = h[12];
          for (size_t k = 0; k < 8 && h.size() >= 21; k++) (k < 4 ? o.ws[k] : o.ww[k - 4]) = h[13 + k].get<int>();
          n.homes.push_back(o);
        }
        for (size_t k = 0; k < 4 && e.contains("wacc"); k++) n.wacc[k] = e["wacc"][k];
        ftthSync(n);
        for (size_t i = 0; i < n.br.size(); i++) n.br[i].since = e["br"][i].value("since", n.since);
        ftth_.push_back(n);
      }
      ftthMergeHomes();
      for (size_t k = 0; k < 3 && k < q["packs"].size(); k++) ftthPacks_[k] = {q["packs"][k][0].get<int>(), q["packs"][k][1].get<int>()};
      ftthAuto_ = q.value("auto", true), ftthLost_ = q.value("lost", 0), ftthBox_ = q.value("box", false), hurtPrice_ = q.value("hurtPrice", 0);
      if (q.contains("hurt"))
        for (size_t k = 0; k < 4 && k < q["hurt"].size(); k++) {
          const auto& h = q["hurt"][k];
          hurt_[k] = {h[0].get<int>(), h[1].get<int>(), h[2].get<int>(), h[3].get<double>(), h[4].get<double>(), h[5].get<int>() != 0, h[6].get<int>() != 0};
        }
    }
    if (j.contains("prepaid")) {
      prepaidState_ = j["prepaid"].value("state", 0);
      prepaidAt_ = j["prepaid"].value("at", 0.0);
      prepaidF_ = j["prepaid"].value("subs", 0.f);
      prepaidPrice_ = j["prepaid"].value("price", 1);
    }
    if (j.contains("core")) {
      corePlan_ = j["core"].value("plan", std::string("e1"));
      coreNext_ = j["core"].value("next", std::string());
      coreSwitchAt_ = j["core"].value("at", -1.0);
      coreWarned_ = j["core"].value("warned", false);
      linkWarned_ = j["core"].value("linkWarned", std::set<std::string>{});
    } else {
      corePlan_ = "e1";
      coreNext_.clear();
      coreSwitchAt_ = -1;
      linkWarned_.clear();
      coreWarned_ = false;
    }
    if (j.contains("eco")) {
      auto& e = j["eco"];
      clientsF_ = e.value("clients", 0.f);
      clients_ = int(clientsF_);
      firstOnAir_ = e.value("firstOnAir", -1.0);
      lastDay_ = e.value("lastDay", -1L);
      lastHour_ = -1;
      monthIncome_ = e.value("mi", 0.f);
      monthCost_ = e.value("mc", 0.f);
      ledger_.clear();
      for (auto& l : e.value("ledger", json::array())) ledger_.push_back({l["t"], l["txt"], l["amt"]});
      leasedPlots_.clear();
      for (auto& p : e.value("plots", json::array())) leasedPlots_.push_back({p["id"], p["rent"], p["since"]});
    } else {
      clientsF_ = 0;
      clients_ = 0;
      firstOnAir_ = -1;
      lastDay_ = -1;
    }
    if (j.contains("env")) {
      auto& e = j["env"];
      env_.cloud = e.value("cloud", 0.3f);
      env_.precip = e.value("precip", 0.f);
      env_.targetCloud = e.value("tc", 0.3f);
      env_.targetPrecip = e.value("tp", 0.f);
      env_.tempOffset = e.value("to", 0.f);
      env_.nextChange = e.value("next", 0.0);
      env_.rng = e.value("rng", 12345u);
      env_.snowCover = e.value("snow", 0.f);
      env_.wet = e.value("wet", 0.f);
      env_.flashlight = e.value("flash", false);
    }
    // operator i sprzęt startowy (starsze zapisy: era GSM, sprzęt z mapy)
    {
      json op = j.value("operator", json::object());
      opName_ = op.value("name", std::string("Twój operator"));
      era_ = op.value("era", 0);
      newEra_ = era_;
      noRivals_ = op.value("solo", false);
      biz_.clear();
      bizSeq_ = 0, bizPick_ = -1, bizLadder_ = -1, bizDo_ = 0;
      if (j.contains("biz")) {
        bizSeq_ = j["biz"].value("seq", 0);
        for (auto& e : j["biz"].value("links", json::array())) {
          BizLink b;
          b.id = e.value("id", std::string()), b.firm = e.value("firm", std::string()), b.town = e.value("town", std::string());
          b.from = e.value("from", std::string()), b.model = e.value("model", std::string());
          b.p = vec3(e["p"][0].get<float>(), e["p"][1].get<float>(), e["p"][2].get<float>()), b.out = vec3(e["out"][0].get<float>(), 0, e["out"][1].get<float>());
          b.wall = e["h"][0].get<float>(), b.roof = e["h"][1].get<float>(), b.mast = e["h"][2].get<float>(), b.drop = e["h"][3].get<float>();
          b.mbps = e.value("mbps", 2), b.price = e.value("price", 0), b.fee = e.value("fee", 0), b.months = e.value("months", 24), b.state = e.value("state", 0);
          b.until = e["t"][0].get<double>(), b.due = e["t"][1].get<double>(), b.ready = e["t"][2].get<double>(), b.since = e["t"][3].get<double>();
          b.self = e.value("self", false), b.late = e.value("late", false), b.near = e.value("near", false), b.far = e.value("far", false);
          b.off = e.value("off", 0.f), b.down = e.value("down", 0.f);
          if (e.contains("step")) b.ns = e["step"][0].get<int>(), b.np = e["step"][1].get<int>(), b.fs = e["step"][2].get<int>(), b.fp = e["step"][3].get<int>();
          biz_.push_back(b);
        }
        if (!biz_.empty()) LOG("Łącza dla firm: %zu", biz_.size());
      }
      json kit = op.value("kit", json::object());
      for (size_t i = 0; i < baseDeviceCount_ && i < S.devices.size(); i++) {
        const std::string id = S.devices[i].id;
        std::string cat = S.devices[i].category;
        if (cat != "antenna" && cat != "rru") continue;
        setDeviceModel(id, kit.value(id, std::string(cat == "antenna" ? "k742215" : "metrosite900")));
      }
    }
    // dokupione urządzenia
    S.devices.resize(baseDeviceCount_);
    for (auto& e : j.value("extraDevices", json::array())) {
      std::string cat = e["cat"];
      std::string model = e.value("model", std::string(cat == "antenna" ? "k742215" : "metrosite900"));
      std::string id = createDevice(model);
      if (id.empty()) continue;
      S.devices.back().id = e["id"];
    }
    auto& b = j["base"];
    doorOpen_ = b.value("door", false);
    doorT_ = doorOpen_ ? 1.f : 0.f;
    rackOpen_ = b.value("rack", false);
    rackT_ = rackOpen_ ? 1.f : 0.f;
    cabOpen_ = b.value("cab", false);
    cabT_ = cabOpen_ ? 1.f : 0.f;
    hasShovel_ = b.value("shovel", false);
    tool_ = b.value("tool", 0);
    renderer_.objects.setInstanceScale("tool_shovel", hasShovel_ ? 0.f : 1.f);
    holes_.clear();
    for (auto& h : j["holes"]) {
      Hole o;
      o.a = jv2(h["a"]);
      o.b = jv2(h["b"]);
      o.radius = h["r"];
      o.depth = h["d"];
      o.mound = jv2(h["m"]);
      o.moundH = h["mh"];
      o.moundR = h["mr"];
      holes_.push_back(o);
    }
    slotDevice_.assign(S.slots.size(), "");
    slotTilt_.assign(S.slots.size(), 2.f);
    if (j.contains("slotMap")) {
      for (size_t i = 0; i < S.slots.size(); i++) {
        slotDevice_[i] = j["slotMap"].value(S.slots[i].id, std::string());
        if (j.contains("tiltMap")) slotTilt_[i] = j["tiltMap"].value(S.slots[i].id, 2.f);
      }
    } else {
      // stary zapis: kolejność slotów bez miejsc na drugie RRU
      std::vector<size_t> legacy;
      for (size_t i = 0; i < S.slots.size(); i++)
        if (S.slots[i].id.find("_rru2") == std::string::npos && S.slots[i].id.find("_ant2") == std::string::npos &&
            S.slots[i].id.find("_rru3") == std::string::npos && S.slots[i].id.find("_rru4") == std::string::npos)
          legacy.push_back(i);
      auto sl = j.value("slots", std::vector<std::string>{});
      auto tl = j.value("tilt", std::vector<float>{});
      for (size_t k = 0; k < sl.size() && k < legacy.size(); k++) slotDevice_[legacy[k]] = sl[k];
      for (size_t k = 0; k < tl.size() && k < legacy.size(); k++) slotTilt_[legacy[k]] = tl[k];
    }
    floorItems_.clear();
    for (auto& it : j["items"]) floorItems_.push_back({it["id"], jv3(it["pos"])});
    auto ropesFrom = [&](const json& arr) {
    std::vector<Rope> out;
    for (auto& rj : arr) {
      Rope r;
      r.type = rj["type"];
      r.color = rj["color"];
      r.seg = rj["seg"];
      r.maxNodes = rj["max"];
      r.longCable = rj["long"];
      r.routed = rj.value("routed", false);
      r.fitted = rj.value("fitted", false);
      r.lane = rj.value("lane", 0);
      r.a = {rj["a"]["att"], rj["a"]["port"]};
      r.b = {rj["b"]["att"], rj["b"]["port"]};
      auto& pts = rj["p"];
      for (size_t k = 0; k + 2 < pts.size(); k += 3) {
        vec3 p(pts[k].get<float>(), pts[k + 1].get<float>(), pts[k + 2].get<float>());
        r.p.push_back(p);
        r.prev.push_back(p);
      }
      if (rj.contains("bur")) {
        r.buried.assign(r.p.size(), 0);
        for (auto& k : rj["bur"])
          if (k.get<int>() >= 0 && k.get<int>() < int(r.buried.size())) r.buried[size_t(k.get<int>())] = 1;
      }
      if (r.p.size() >= 2) out.push_back(r);
    }
    return out;
    };
    ropes_ = ropesFrom(j["ropes"]);
    holdRope_ = -1;
    carrying_.clear();
    hoistTarget_ = hoistT_ = j["hoist"].value("t", 0.f);
    hoistItem_ = j["hoist"].value("item", std::string());
    deliveries_.clear();
    for (auto& d : j.value("deliveries", json::array())) {
      std::string model = d.value("model", std::string());
      if (model.empty()) model = d.value("cat", std::string()) == "antenna" ? "k742215" : "metrosite900";
      deliveries_.push_back({model, d["t"].get<double>(), d.value("site", std::string())});
    }
    if (j.contains("market")) {
      auto& mk = j["market"];
      licences_ = mk.value("licences", std::set<int>{900});
      spectrum_.clear();
      for (auto& q : mk.value("spectrum", json::array()))
        spectrum_[q["lic"].get<int>()] = {q["mhz"].get<float>(), q["q"].get<float>(), q.value("range", std::string())};
      split900_ = split900New_ = {};
      split900At_ = -1;
      split900Edit_ = false;
      if (mk.contains("split900")) {
        const auto& q = mk["split900"];
        split900_ = {q[0].get<float>(), q[1].get<float>()}, split900New_ = {q[2].get<float>(), q[3].get<float>()}, split900At_ = q[4].get<double>();
      }
      auctions_.clear();
      for (auto& a : mk.value("auctions", json::array())) {
        Auction o;
        o.id = a["id"];
        o.bid = a["bid"];
        o.state = a["state"];
        o.paid = a.value("paid", false);
        o.payBy = a.value("payBy", 0.0);
        o.reviewed = a.value("reviewed", false);
        o.block = a.value("block", -1);
        auctions_.push_back(o);
      }
      inbox_.clear();
      for (auto& m : mk.value("inbox", json::array())) inbox_.push_back({m["t"], m["from"], m["title"], m["body"], m["read"]});
      announcedModels_ = mk.value("announced", std::set<std::string>{});
    }
    if (j.contains("van") && ourVan_.active) {
      ourVan_.pos = jv3(j["van"]["pos"]);
      ourVan_.yaw = j["van"]["yaw"];
      ourVan_.tSlide = ourVan_.slide = j["van"].value("slide", 0.f);
      ourVan_.tRear = ourVan_.rearL = ourVan_.rearR = j["van"].value("rear", 0.f);
      updateVehicleMatrix(ourVan_);
    }
    mud_.clear();
    ruts_.clear();
    if (j.contains("mud")) {
      deform_.pts.clear();
      if (j["mud"].value("soil", false))
        for (auto& c : j["mud"]["cells"]) {
          int64_t k = c[0].get<int64_t>();
          deform_.set(int(k >> 32), int(int32_t(k & 0xffffffff)), c[1].get<float>());
        }
      for (auto& r : j["mud"]["ruts"]) {
        std::vector<vec4> pts;
        for (auto& p : r) pts.push_back(vec4(p[0].get<float>(), p[1].get<float>(), p[2].get<float>(), p[3].get<float>()));
        if (!pts.empty()) ruts_.push_back(pts);
      }
      lastMudHour_ = j["mud"].value("hour", -1.0);
    }
    for (int& r : rutOf_) r = -1;
    stuck_ = false;
    inVan_ = false;
    vanPhase_ = 0;
    courier_.active = false;
    courierCargo_.clear();
    tutOn_ = j["tutorial"].value("on", false);
    tutStep_ = j["tutorial"].value("step", 0);
    tutHidden_ = j["tutorial"].value("hidden", false);
    tutWelcome_ = false;
    climbing_ = false;
    panel_ = Interact::None;
    // kamera i tryb
    auto& o = j["op"];
    op_.set(jv3(o["target"]), o["yaw"], o["pitch"], o["dist"], true);
    op_.apply(cam_, map_, us_.controls);
    // stan „poprzedni” = bieżący, żeby nie sypać komunikatami po wczytaniu
    NetState ns = computeNetwork();
    officeWasOnline_ = ns.office;
    stationWasReady_ = stationState().ready;
    towerWasOnAir_ = 0;
    for (int k = 0; k < 3; k++)
      if (ns.sec[k].onAir) towerWasOnAir_ |= 1 << k;
    sites_.clear();
    fibCleared_.clear();
    fibPlanKey_.clear();
    for (auto& e : j.value("sites", json::array())) {
      Site s;
      s.id = e["id"];
      s.plotId = e["plot"];
      s.tower = e["tower"];
      s.pos = jv3(e["pos"]);
      s.rot = e["rot"];
      s.buildStart = e["b0"];
      s.buildEnd = e["b1"];
      s.built = e["built"];
      for (int k = 0; k < 3; k++) {
        for (auto [dst, key] : {std::pair{&s.sec[k], "sec"}, std::pair{&s.plan[k], "plan"}}) {
          auto& c = e[key][k];
          dst->ant = c["ant"];
          dst->rru = c["rru"];
          dst->rru2 = c["rru2"];
          dst->tilt = c["tilt"];
        }
      }
      s.installEnd = e["inst"];
      s.link = e["link"];
      s.linkTo = e["linkTo"];
      s.planLink = e["planLink"];
      s.planLinkTo = e["planLinkTo"];
      s.link2 = e.value("link2", std::string());
      s.linkTo2 = e.value("linkTo2", std::string());
      s.planLink2 = e.value("planLink2", std::string());
      s.planLinkTo2 = e.value("planLinkTo2", std::string());
      for (auto [f, key] : {std::pair{&s.fib, "fib"}, std::pair{&s.fibNew, "fibNew"}}) {
        if (!e.contains(key)) continue;
        const auto& q = e[key];
        f->model = q["model"], f->to = q["to"], f->done = q.value("done", 0.f), f->since = q.value("since", 0.0);
        for (auto& p : q["path"]) f->path.push_back({vec3(p[0].get<float>(), p[1].get<float>(), p[2].get<float>()), p[3].get<int>()});
      }
      s.gateOpen = e.value("gate", false);
      s.installStart = e.value("inst0", s.installEnd >= 0 ? s.installEnd - 4.0 * 1440.0 : -1.0);
      s.farDone = e.value("farDone", false);
      s.off = s.installEnd >= 0 ? e.value("off", 0) : 0;
      s.crewFit = e.value("crewFit", false);
      s.crewWire = e.value("crewWire", false);
      s.rival = e.value("rival", -1);
      s.coloRent = e.value("coloRent", 0.f);
      s.gateT = s.gateOpen ? 1.f : 0.f;
      if (s.rival >= 0 && s.rival < int(rivals_.size())) {   // kolokacja: wieża konkurenta zostaje taka, na jakiej wisi nasz sprzęt
        rivals_[size_t(s.rival)].tower = s.tower;
        rivals_[size_t(s.rival)].pos = s.pos;
        rivals_[size_t(s.rival)].rot = s.rot;
      }
      float yardDy = 0;   // starsze zapisy: plac na zboczu leżał na wysokości środka – podnosimy go na nasyp (i kable, sprzęt)
      if (fenceSize(s.tower) > 0) {
        float ny = yardTop(s.pos, s.rot, s.tower);
        if (ny > s.pos.y + 0.02f) {
          yardDy = ny - s.pos.y;
          s.pos.y = ny;
          float r = fenceSize(s.tower) * 0.75f + 2.f;
          for (auto& [fid, fp] : floorItems_)
            if (glm::length(vec2(fp.x - s.pos.x, fp.z - s.pos.z)) < r) fp.y += yardDy;
          if (glm::length(vec2(walk_.pos.x - s.pos.x, walk_.pos.z - s.pos.z)) < r) walk_.pos.y += yardDy;
          LOG("Plac %s podniesiony na nasyp o %.2f m", s.id.c_str(), yardDy);
        }
      }
      sites_.push_back(s);
      Site& ns = sites_.back();
      if (ns.built) buildSiteStation(ns);
      if (ns.station && e.contains("station")) {
        auto& sj = e["station"];
        StationStore& st = ns.store;
        st.ropes = ropesFrom(sj["ropes"]);
        if (yardDy > 0)
          for (auto& r : st.ropes) {
            for (auto& q : r.p) q.y += yardDy;
            r.prev = r.p;
          }
        for (size_t i = 0; i < st.st.slots.size(); i++) {
          st.slotDevice[i] = sj["slotMap"].value(st.st.slots[i].id, std::string());
          st.slotTilt[i] = sj["tiltMap"].value(st.st.slots[i].id, 2.f);
        }
        st.cabOpen = sj.value("cab", false);
        st.cabT = st.cabOpen ? 1.f : 0.f;
        st.hoistT = sj.value("hoist", 0.f);
        st.hoistItem = sj.value("hoistItem", std::string());
      }
    }
    vanCargo_.clear();
    for (auto& e : j.value("vanCargo", json::array())) vanCargo_[e["id"].get<std::string>()] = jv3(e["l"]);
    inCargo_ = false;
    pem_.clear();
    pemOk_.clear();
    pemCut_.clear();
    pemVan_.active = false;
    pemTripod_ = false;
    if (j.contains("pem")) {
      auto& pm = j["pem"];
      for (auto& c : pm["cases"]) {
        PemCase pc;
        pc.site = c["site"];
        pc.visit = c["visit"];
        pc.visits = c["visits"];
        pc.no = c["no"];
        pem_.push_back(pc);
      }
      for (auto& [k, v] : pm["ok"].items()) pemOk_[k] = v.get<std::set<int>>();
      pemCut_ = pm.value("cut", std::map<std::string, float>{});
      pemSeq_ = pm.value("seq", 1);
    } else {
      // zapis sprzed pomiarów PEM: działające nadajniki uznajemy za zatwierdzone
      pemOk_["base"] = readyLayers("base");
    }
    // stan sieci nieaktywnych stacji (zapamiętywany przy przełączaniu) – policz od razu po wczytaniu
    for (size_t i = 0; i < sites_.size(); i++)
      if (sites_[i].station) {
        activateStation(int(i), true);
        revalidateRoutes();
        if (holdRope_ < 0) layCables(true);
        for (int k = 0; k < 90; k++) updateRopes(1.f / 60.f);   // kable tej stacji układają się (i dopasowują jumpery)
        activateStation(-1, true);
      }
    // kable z zapisu, które leżą poniżej powierzchni (np. starsze zapisy), wyciągamy na grunt
    revalidateRoutes();   // baza (aktywna po cyklu stacji): kable do przeniesionych gniazd ułożą się od nowa
    settleRopes(ropes_);
    for (auto& st : sites_) settleRopes(st.store.ropes);
    coverageKey_ = -1;
    sig_.clear();        // inny zapis – mapa sygnału i siatki kabli od nowa
    ropeGeo_.clear();
    state_ = State::Playing;
    overlay_ = Overlay::None;
    if (j.value("mode", std::string("operator")) == "walk") {
      mode_ = Mode::Walk;
      auto& w = j["walk"];
      walk_.pos = jv3(w["pos"]);
      walk_.vel = vec3(0);
      walk_.yaw = w["yaw"];
      walk_.pitch = w["pitch"];
      win_.setCursorCaptured(true);
    } else {
      mode_ = Mode::Operator;
      win_.setCursorCaptured(false);
    }
    autosaveT_ = 0;
    toast("Wczytano zapis gry");
    return true;
  } catch (const std::exception& e) {
    LOG("Błąd wczytywania zapisu: %s", e.what());
    toast("Nie udało się wczytać zapisu");
    return false;
  }
}
