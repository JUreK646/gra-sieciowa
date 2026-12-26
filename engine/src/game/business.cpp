// Kredyty i reklama: bank pożycza na rozbudowę sieci (raty co miesiąc), kampanie reklamowe podnoszą rozpoznawalność
// marki – więcej nowych umów i szybszy przyrost klientów w zasięgu sieci.

#include "game/game.h"
#include <algorithm>
#include <cmath>

namespace {
std::string zl0(double v) {
  char b[48];
  std::snprintf(b, sizeof(b), "%.0f", std::abs(v));
  std::string s = b, o;
  int n = int(s.size());
  for (int i = 0; i < n; i++) {
    o += s[size_t(i)];
    int left = n - i - 1;
    if (left > 0 && left % 3 == 0) o += "\xC2\xA0";
  }
  return (v < 0 ? "−" : "") + o + " zł";
}
}  // namespace

// ------------------------------------------------------------------ kredyty

float Game::loanRate(float y) const {
  // kredyt obrotowy dla firmy w Polsce (WIBOR + marża) – przybliżenie
  if (y < 2001) return 0.195f;
  if (y < 2002) return 0.175f;
  if (y < 2003) return 0.13f;
  if (y < 2004) return 0.095f;
  if (y < 2008) return 0.085f;
  if (y < 2009.5f) return 0.095f;
  if (y < 2013) return 0.08f;
  if (y < 2021) return 0.055f;
  if (y < 2022) return 0.045f;
  if (y < 2024) return 0.10f;
  return 0.085f;
}

double Game::loanLimit() const {
  // bank patrzy na skalę firmy: abonenci, zbudowane stacje, saldo
  // bank patrzy na skalę firmy (abonenci, stacje); łącznie najwyżej 10 mln zł zadłużenia
  double lim = 2000000.0 + clients_ * 5000.0;
  for (auto& s : sites_) lim += s.built ? 500000.0 : 0.0;
  lim = std::min(lim, 10000000.0);
  double debt = 0;
  for (auto& l : loans_) debt += l.left;
  return std::max(0.0, std::floor((lim - debt) / 10000.0) * 10000.0);
}

double Game::loanPayment(double amount, float rate, int months) const {
  double r = rate / 12.0;
  if (r <= 0) return amount / months;
  return amount * r / (1.0 - std::pow(1.0 + r, -months));
}

bool Game::takeLoan(double amount, int months, std::string* why) {
  if (amount <= 0 || months <= 0) return false;
  if (amount > loanLimit()) {
    if (why) *why = "Bank nie pożyczy tyle – limit " + zl0(loanLimit());
    return false;
  }
  if (loans_.size() >= 10) {
    if (why) *why = "Masz już 10 kredytów – spłać któryś";
    return false;
  }
  GameDate d = gameDate(clock_.minutes);
  float rate = loanRate(d.year + d.yday / 365.f);
  Loan l;
  l.left = amount;
  l.taken = amount;
  l.rate = rate;
  l.monthsLeft = months;
  l.payment = loanPayment(amount, rate, months);
  l.start = clock_.minutes;
  loans_.push_back(l);
  double fee = std::round(amount * 0.015);   // prowizja za udzielenie
  money_ += amount - fee;
  char b[320];
  std::snprintf(b, sizeof(b), "Udzieliliśmy kredytu obrotowego %s na %d mies., oprocentowanie %.1f%% rocznie. Prowizja %s została potrącona. "
                "Rata %s pobierana 1. dnia każdego miesiąca. Wcześniejsza spłata bez dodatkowych opłat (program Bank).",
                zl0(amount).c_str(), months, rate * 100.f, zl0(fee).c_str(), zl0(l.payment).c_str());
  mail("Bank Wilga S.A.", "Kredyt udzielony – " + zl0(amount), b);
  return true;
}

void Game::repayLoan(size_t i) {
  if (i >= loans_.size()) return;
  Loan& l = loans_[i];
  if (money_ < l.left) {
    toast("Za mało pieniędzy na spłatę – potrzeba " + zl0(l.left));
    return;
  }
  money_ -= l.left;
  mail("Bank Wilga S.A.", "Kredyt spłacony", "Dziękujemy – kredyt " + zl0(l.taken) + " został spłacony w całości przed terminem.");
  loans_.erase(loans_.begin() + long(i));
}

void Game::payLoanInstallments() {
  for (size_t i = 0; i < loans_.size();) {
    Loan& l = loans_[i];
    double interest = l.left * l.rate / 12.0;
    double pay = std::min(l.payment, l.left + interest);
    l.left = std::max(0.0, l.left + interest - pay);
    l.monthsLeft--;
    money_ -= pay;
    monthCost_ += float(pay);
    if (l.monthsLeft <= 0 || l.left < 1.0) {
      mail("Bank Wilga S.A.", "Kredyt spłacony", "Ostatnia rata kredytu " + zl0(l.taken) + " pobrana – kredyt spłacony.");
      loans_.erase(loans_.begin() + long(i));
      continue;
    }
    i++;
  }
  if (!loans_.empty() && money_ < 0)
    mail("Bank Wilga S.A.", "Debet na rachunku", "Po pobraniu raty saldo jest ujemne (" + zl0(money_) + "). Uzupełnij środki – debet obciążamy odsetkami.");
}

// ------------------------------------------------------------------ reklama

const std::vector<Game::CampaignDef>& Game::campaignDefs() const {
  static const std::vector<CampaignDef> v = {
      {"ulotki", "Ulotki do skrzynek", "Ulotki z ofertą w skrzynkach pocztowych w miejscowościach w zasięgu.", 4500, 30, 0.04f, 2000, 2100},
      {"plakaty", "Plakaty i billboardy", "Billboardy przy drogach wjazdowych i plakaty w centrach miejscowości.", 18000, 30, 0.08f, 2000, 2100},
      {"prasa", "Ogłoszenia w prasie lokalnej", "Całostronicowe ogłoszenia w tygodnikach powiatowych.", 9500, 30, 0.05f, 2000, 2016},
      {"radio", "Reklama w radiu lokalnym", "Spoty 30 s w lokalnej rozgłośni, 8 emisji dziennie.", 32000, 30, 0.11f, 2000, 2100},
      {"tv", "Spot w telewizji regionalnej", "Kampania w regionalnym paśmie telewizji publicznej i kablówce.", 85000, 30, 0.2f, 2000, 2100},
      {"telefon", "Promocja: telefon za 1 zł", "Dopłacamy do telefonów przy umowie na 24 miesiące – mocno przyciąga nowych klientów.", 60000, 60, 0.17f,
       2000, 2100},
      {"internet", "Reklama w internecie", "Banery na portalach i reklama w wyszukiwarce.", 15000, 30, 0.08f, 2004, 2100},
      {"social", "Kampania w mediach społecznościowych", "Reklamy wideo i posty sponsorowane kierowane do mieszkańców regionu.", 20000, 30, 0.1f,
       2010, 2100},
  };
  return v;
}

bool Game::startCampaign(const std::string& id, std::string* why) {
  const CampaignDef* d = nullptr;
  for (auto& c : campaignDefs())
    if (c.id == id) d = &c;
  if (!d) return false;
  if (money_ < d->price) {
    if (why) *why = "Za mało pieniędzy";
    return false;
  }
  money_ -= d->price;
  monthCost_ += float(d->price);
  bool ext = false;
  for (auto& c : campaigns_)
    if (c.id == id) {   // ta sama kampania – przedłużenie
      c.end = std::max(c.end, clock_.minutes) + d->days * 1440.0;
      ext = true;
    }
  if (!ext) campaigns_.push_back({id, clock_.minutes + d->days * 1440.0});
  mail("Agencja reklamowa Kreator", (ext ? "Przedłużona kampania: " : "Start kampanii: ") + d->name,
       d->desc + " Koszt " + zl0(d->price) + ", czas " + std::to_string(d->days) + " dni. Kampania podnosi rozpoznawalność marki – "
       "więcej mieszkańców w zasięgu sieci podpisuje umowy i szybciej przybywa klientów.");
  return true;
}

void Game::updateAwareness(float hours) {
  // każda trwająca kampania podnosi rozpoznawalność (z nasyceniem), po kampanii wygasa (stała ~4 miesiące)
  float add = 0;
  for (auto& c : campaigns_)
    for (auto& d : campaignDefs())
      if (d.id == c.id && clock_.minutes < c.end) add += d.strength * 2.5f / (d.days * 24.f) * hours;
  awareness_ += add * (1.f - awareness_);
  awareness_ *= std::exp(-hours / (120.f * 24.f));
  awareness_ = std::clamp(awareness_, 0.f, 1.f);
  for (size_t i = 0; i < campaigns_.size();)
    if (clock_.minutes >= campaigns_[i].end) {
      for (auto& d : campaignDefs())
        if (d.id == campaigns_[i].id) mail("Agencja reklamowa Kreator", "Koniec kampanii: " + d.name, "Kampania dobiegła końca. Rozpoznawalność marki będzie powoli spadać – zamów kolejną, żeby ją utrzymać.");
      campaigns_.erase(campaigns_.begin() + long(i));
    } else
      i++;
}
