/*
 * finance.cpp — Personal Finance Manager v1.0
 * Compile:  g++ -std=c++17 -o finance finance.cpp
 * Run:      ./finance
 *
 * Data:     ~/.config/finance/data.dat
 * Config:   ~/.config/finance/config.dat
 * Auth:     ~/.config/finance/auth.dat
 *
 * Features:
 *   - Dashboard with net worth snapshot
 *   - Transactions (income / expense) with categories & tags
 *   - Goals with progress bar (savings targets)
 *   - Loans (what you owe / what others owe you)
 *   - Tax records (estimated tax, paid tax)
 *   - Monthly / yearly reports
 *   - Budget boxes (envelope budgeting per category)
 *   - PIN login + themes (default / solarized / nord / mono / dracula)
 *   - Currency: Rial (﷼) by default, configurable symbol
 *   - IRR dual display: every amount shown as ﷼Rials  (Tomans T), toggleable
 *   - Export to plain-text report
 */

#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <iomanip>
#include <optional>
#include <ctime>
#include <map>
#include <set>
#include <numeric>
#include <functional>
#include <sys/stat.h>
#include <unistd.h>
#include <pwd.h>
#include <cmath>

// ── Themes ────────────────────────────────────────────────────────────────────

struct Theme {
    std::string name;
    std::string reset, bold, dim;
    std::string red, green, yellow, cyan, magenta, blue, white;
    std::string bgRed, bgGreen;
    std::string accent, success, warn, err;
};

Theme makeTheme(const std::string& name) {
    Theme t;
    t.name   = name;
    t.reset  = "\033[0m";
    t.bold   = "\033[1m";
    t.dim    = "\033[2m";
    t.bgRed  = "\033[41m";
    t.bgGreen= "\033[42m";

    if (name == "solarized") {
        t.red     = "\033[31m"; t.green   = "\033[32m"; t.yellow  = "\033[33m";
        t.cyan    = "\033[96m"; t.magenta = "\033[35m"; t.blue    = "\033[94m";
        t.white   = "\033[37m";
        t.accent  = "\033[96m"; t.success = "\033[32m"; t.warn    = "\033[33m"; t.err = "\033[31m";
    } else if (name == "nord") {
        t.red     = "\033[91m"; t.green   = "\033[92m"; t.yellow  = "\033[93m";
        t.cyan    = "\033[94m"; t.magenta = "\033[95m"; t.blue    = "\033[94m";
        t.white   = "\033[97m";
        t.accent  = "\033[94m"; t.success = "\033[92m"; t.warn    = "\033[93m"; t.err = "\033[91m";
    } else if (name == "dracula") {
        t.red     = "\033[91m"; t.green   = "\033[92m"; t.yellow  = "\033[93m";
        t.cyan    = "\033[96m"; t.magenta = "\033[95m"; t.blue    = "\033[34m";
        t.white   = "\033[97m";
        t.accent  = "\033[95m"; t.success = "\033[92m"; t.warn    = "\033[93m"; t.err = "\033[91m";
    } else if (name == "mono") {
        t.red     = "\033[1m"; t.green = ""; t.yellow = "\033[1m";
        t.cyan    = "\033[1m"; t.magenta = "\033[1m"; t.blue = ""; t.white = "";
        t.accent  = "\033[1m"; t.success = ""; t.warn = "\033[1m"; t.err = "\033[1m";
    } else { // default
        t.red     = "\033[31m"; t.green   = "\033[32m"; t.yellow  = "\033[33m";
        t.cyan    = "\033[36m"; t.magenta = "\033[35m"; t.blue    = "\033[34m";
        t.white   = "\033[37m";
        t.accent  = "\033[36m"; t.success = "\033[32m"; t.warn    = "\033[33m"; t.err = "\033[31m";
    }
    return t;
}

Theme gTheme = makeTheme("default");

#define RESET   gTheme.reset
#define BOLD    gTheme.bold
#define DIM     gTheme.dim
#define RED     gTheme.red
#define GREEN   gTheme.green
#define YELLOW  gTheme.yellow
#define CYAN    gTheme.cyan
#define MAGENTA gTheme.magenta
#define BLUE    gTheme.blue
#define WHITE   gTheme.white
#define BG_RED  gTheme.bgRed
#define ACCENT  gTheme.accent
#define SUCCESS gTheme.success
#define WARN    gTheme.warn
#define ERR     gTheme.err

// ── Data structures ───────────────────────────────────────────────────────────

// Transaction: income or expense
struct Transaction {
    int         id;
    std::string type;       // "income" or "expense"
    long long   amount;     // in smallest currency unit (Rial)
    std::string category;   // e.g. "food", "salary", "rent"
    std::string date;       // YYYY-MM-DD
    std::string desc;       // description
    std::string tags;       // space-separated
    std::string notes;
    bool        taxable = false;  // counts toward taxable income
};

// Goal: savings target with progress tracking
struct Goal {
    int         id;
    std::string name;
    long long   target;     // amount to reach
    long long   saved;      // current saved amount
    std::string deadline;   // YYYY-MM-DD or ""
    std::string notes;
    bool        achieved = false;
};

// Loan: money lent or borrowed
struct Loan {
    int         id;
    std::string direction; // "borrowed" (you owe) or "lent" (they owe you)
    std::string party;     // name of person / institution
    long long   principal; // original amount
    long long   paid;      // amount paid/received so far
    std::string date;      // date of loan
    std::string dueDate;   // due date
    std::string notes;
    bool        closed = false;
};

// TaxRecord: for a given year
struct TaxRecord {
    int         id;
    int         year;
    long long   taxableIncome;
    long long   estimatedTax;
    long long   paidTax;
    std::string notes;
};

// Budget box: envelope budgeting — allocate a monthly amount per category
struct BudgetBox {
    int         id;
    std::string category;
    long long   monthlyLimit; // 0 = no limit
    std::string notes;
};

// Config
struct Config {
    std::string dataPath;
    std::string authPath;
    std::string theme        = "default";
    std::string currency     = "\xEF\xB7\xBC";  // ﷼ (Rial sign, UTF-8)
    bool        loginEnabled = false;
    bool        confirmDelete= true;
    // tax rate percent (integer) for estimates
    int         taxRatePct   = 10;
    // dual display: show Tomans alongside Rials (1 Toman = 10 Rials)
    bool        showToman    = true;
};

// ── Globals ───────────────────────────────────────────────────────────────────

Config      gCfg;
std::string gConfigPath;

// ── Path helpers ──────────────────────────────────────────────────────────────

std::string getHomeDir() {
    const char* h = getenv("HOME");
    if (h) return std::string(h);
    struct passwd* pw = getpwuid(getuid());
    return pw ? std::string(pw->pw_dir) : ".";
}

void mkdirP(const std::string& path) {
    std::string tmp = path;
    for (size_t i = 1; i < tmp.size(); i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0'; mkdir(tmp.c_str(), 0755); tmp[i] = '/';
        }
    }
    mkdir(tmp.c_str(), 0755);
}

std::string defaultDataPath()   { return getHomeDir() + "/.config/finance/data.dat"; }
std::string defaultConfigPath() { return getHomeDir() + "/.config/finance/config.dat"; }
std::string defaultAuthPath()   { return getHomeDir() + "/.config/finance/auth.dat"; }

// ── Date helpers ──────────────────────────────────────────────────────────────

std::string todayStr() {
    time_t now = time(nullptr);
    struct tm* t = localtime(&now);
    char buf[32];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", t->tm_year+1900, t->tm_mon+1, t->tm_mday);
    return std::string(buf);
}

std::string currentYearStr() {
    time_t now = time(nullptr);
    struct tm* t = localtime(&now);
    char buf[32];
    snprintf(buf, sizeof(buf), "%04d", t->tm_year+1900);
    return std::string(buf);
}

std::string currentMonthStr() {  // YYYY-MM
    time_t now = time(nullptr);
    struct tm* t = localtime(&now);
    char buf[32];
    snprintf(buf, sizeof(buf), "%04d-%02d", t->tm_year+1900, t->tm_mon+1);
    return std::string(buf);
}

bool isValidDate(const std::string& s) {
    if (s.size() != 10) return false;
    return s[4] == '-' && s[7] == '-';
}

int dateDaysDiff(const std::string& d) { // days until date (negative = past)
    if (d.empty()) return 9999;
    struct tm t1={}, t2={};
    std::string today = todayStr();
    sscanf(today.c_str(), "%d-%d-%d", &t1.tm_year, &t1.tm_mon, &t1.tm_mday);
    sscanf(d.c_str(),     "%d-%d-%d", &t2.tm_year, &t2.tm_mon, &t2.tm_mday);
    t1.tm_year-=1900; t1.tm_mon-=1;
    t2.tm_year-=1900; t2.tm_mon-=1;
    return (int)((mktime(&t2)-mktime(&t1))/86400);
}

// ── Number helpers ────────────────────────────────────────────────────────────

// Format a large number with comma separators  e.g.  1234567 -> "1,234,567"
std::string fmtNum(long long n) {
    bool neg = n < 0;
    std::string s = std::to_string(neg ? -n : n);
    int ins = (int)s.size() - 3;
    while (ins > 0) { s.insert(ins, ","); ins -= 3; }
    return (neg ? "-" : "") + s;
}

// Rial only:  ﷼1,234,567
std::string fmtRial(long long n) {
    return gCfg.currency + fmtNum(n);
}

// Toman only: 123,456 T  (1 Toman = 10 Rials)
std::string fmtToman(long long rials) {
    long long tomans = rials / 10;
    long long frac   = std::abs(rials % 10);
    std::string s = fmtNum(tomans);
    if (frac != 0) s += "." + std::to_string(frac);
    return s + " T";
}

// Full display: ﷼1,234,567  (123,456 T)
// Compact (for table columns): ﷼1,234,567
std::string fmtMoney(long long n) {
    if (!gCfg.showToman) return fmtRial(n);
    return fmtRial(n) + "  (" + fmtToman(n) + ")";
}

// Compact — Rial only, no Toman, used in tight table columns
std::string fmtMoneyC(long long n) {
    return fmtRial(n);
}

long long parseMoney(const std::string& s) {
    std::string clean;
    for (char c : s) if (isdigit(c) || c == '-') clean += c;
    if (clean.empty()) return 0;
    try { return std::stoll(clean); } catch (...) { return 0; }
}

// A simple progress bar  ████░░░░  pct 0-100
std::string progressBar(int pct, int width = 20) {
    pct = std::max(0, std::min(100, pct));
    int filled = pct * width / 100;
    std::string bar = "[";
    for (int i = 0; i < width; i++) bar += (i < filled ? "█" : "░");
    bar += "] " + std::to_string(pct) + "%";
    return bar;
}

// ── Auth helpers ──────────────────────────────────────────────────────────────

std::string hashPin(const std::string& pin) {
    size_t h = 5381;
    for (char c : pin) h = ((h << 5) + h) + (unsigned char)c;
    h ^= (h >> 16); h *= 0x45d9f3b; h ^= (h >> 16);
    std::ostringstream oss;
    oss << std::hex << std::setw(16) << std::setfill('0') << h;
    return oss.str();
}

void saveAuth(const std::string& pinHash) {
    mkdirP(gCfg.authPath.substr(0, gCfg.authPath.rfind('/')));
    std::ofstream f(gCfg.authPath);
    f << pinHash << "\n";
}

std::string loadAuth() {
    std::ifstream f(gCfg.authPath);
    if (!f.is_open()) return "";
    std::string h; std::getline(f, h);
    return h;
}

std::string readPin(const std::string& prompt) {
    std::cout << prompt; std::cout.flush();
    system("stty -echo");
    std::string pin; std::getline(std::cin, pin);
    system("stty echo");
    std::cout << "\n";
    return pin;
}

bool loginScreen();
void setupPin(bool disable = false);

// ── Config persistence ────────────────────────────────────────────────────────

void saveConfig() {
    mkdirP(gConfigPath.substr(0, gConfigPath.rfind('/')));
    std::ofstream f(gConfigPath);
    f << "CONFIG|dataPath|"     << gCfg.dataPath     << "\n";
    f << "CONFIG|theme|"        << gCfg.theme         << "\n";
    f << "CONFIG|currency|"     << gCfg.currency      << "\n";
    f << "CONFIG|loginEnabled|" << gCfg.loginEnabled  << "\n";
    f << "CONFIG|confirmDelete|"<< gCfg.confirmDelete << "\n";
    f << "CONFIG|taxRatePct|"   << gCfg.taxRatePct    << "\n";
    f << "CONFIG|showToman|"    << gCfg.showToman     << "\n";
}

void loadConfig() {
    gConfigPath      = defaultConfigPath();
    gCfg.dataPath    = defaultDataPath();
    gCfg.authPath    = defaultAuthPath();

    std::ifstream f(gConfigPath);
    if (!f.is_open()) return;
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string kind, key, val;
        std::getline(ss, kind, '|'); std::getline(ss, key, '|'); std::getline(ss, val);
        if (kind != "CONFIG") continue;
        if (key == "dataPath")     gCfg.dataPath     = val;
        if (key == "theme")        gCfg.theme         = val;
        if (key == "currency")     gCfg.currency      = val;
        if (key == "loginEnabled") gCfg.loginEnabled  = (val == "1");
        if (key == "confirmDelete")gCfg.confirmDelete = (val == "1");
        if (key == "taxRatePct")   try { gCfg.taxRatePct = std::stoi(val); } catch(...) {}
        if (key == "showToman")    gCfg.showToman     = (val == "1");
    }
}

// ── Encode helpers for pipe-delimited storage ─────────────────────────────────

std::string encodeStr(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '|')  out += "\\p";
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return out;
}

std::string decodeStr(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i+1 < s.size()) {
            if      (s[i+1] == 'p') { out += '|';  i++; }
            else if (s[i+1] == 'n') { out += '\n'; i++; }
            else out += s[i];
        } else out += s[i];
    }
    return out;
}

// ── Data persistence ──────────────────────────────────────────────────────────

struct AppData {
    std::vector<Transaction> txns;
    std::vector<Goal>        goals;
    std::vector<Loan>        loans;
    std::vector<TaxRecord>   taxes;
    std::vector<BudgetBox>   boxes;
};

void saveAll(const AppData& d) {
    mkdirP(gCfg.dataPath.substr(0, gCfg.dataPath.rfind('/')));
    std::ofstream f(gCfg.dataPath);

    for (const auto& t : d.txns)
        f << "TXN|" << t.id << "|" << t.type << "|" << t.amount << "|"
          << encodeStr(t.category) << "|" << t.date << "|"
          << encodeStr(t.desc) << "|" << encodeStr(t.tags) << "|"
          << encodeStr(t.notes) << "|" << t.taxable << "\n";

    for (const auto& g : d.goals)
        f << "GOAL|" << g.id << "|" << encodeStr(g.name) << "|"
          << g.target << "|" << g.saved << "|"
          << g.deadline << "|" << encodeStr(g.notes) << "|" << g.achieved << "\n";

    for (const auto& l : d.loans)
        f << "LOAN|" << l.id << "|" << l.direction << "|"
          << encodeStr(l.party) << "|" << l.principal << "|" << l.paid << "|"
          << l.date << "|" << l.dueDate << "|"
          << encodeStr(l.notes) << "|" << l.closed << "\n";

    for (const auto& r : d.taxes)
        f << "TAX|" << r.id << "|" << r.year << "|"
          << r.taxableIncome << "|" << r.estimatedTax << "|" << r.paidTax << "|"
          << encodeStr(r.notes) << "\n";

    for (const auto& b : d.boxes)
        f << "BOX|" << b.id << "|" << encodeStr(b.category) << "|"
          << b.monthlyLimit << "|" << encodeStr(b.notes) << "\n";
}

void loadAll(AppData& d) {
    std::ifstream f(gCfg.dataPath);
    if (!f.is_open()) return;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::vector<std::string> flds;
        { std::istringstream ss(line); std::string tok;
          while (std::getline(ss, tok, '|')) flds.push_back(tok); }
        if (flds.empty()) continue;
        const std::string& kind = flds[0];

        try {
            if (kind == "TXN" && flds.size() >= 10) {
                Transaction t;
                t.id       = std::stoi(flds[1]);
                t.type     = flds[2];
                t.amount   = std::stoll(flds[3]);
                t.category = decodeStr(flds[4]);
                t.date     = flds[5];
                t.desc     = decodeStr(flds[6]);
                t.tags     = decodeStr(flds[7]);
                t.notes    = decodeStr(flds[8]);
                t.taxable  = (flds[9] == "1");
                d.txns.push_back(t);
            } else if (kind == "GOAL" && flds.size() >= 8) {
                Goal g;
                g.id       = std::stoi(flds[1]);
                g.name     = decodeStr(flds[2]);
                g.target   = std::stoll(flds[3]);
                g.saved    = std::stoll(flds[4]);
                g.deadline = flds[5];
                g.notes    = decodeStr(flds[6]);
                g.achieved = (flds[7] == "1");
                d.goals.push_back(g);
            } else if (kind == "LOAN" && flds.size() >= 10) {
                Loan l;
                l.id        = std::stoi(flds[1]);
                l.direction = flds[2];
                l.party     = decodeStr(flds[3]);
                l.principal = std::stoll(flds[4]);
                l.paid      = std::stoll(flds[5]);
                l.date      = flds[6];
                l.dueDate   = flds[7];
                l.notes     = decodeStr(flds[8]);
                l.closed    = (flds[9] == "1");
                d.loans.push_back(l);
            } else if (kind == "TAX" && flds.size() >= 7) {
                TaxRecord r;
                r.id            = std::stoi(flds[1]);
                r.year          = std::stoi(flds[2]);
                r.taxableIncome = std::stoll(flds[3]);
                r.estimatedTax  = std::stoll(flds[4]);
                r.paidTax       = std::stoll(flds[5]);
                r.notes         = decodeStr(flds[6]);
                d.taxes.push_back(r);
            } else if (kind == "BOX" && flds.size() >= 5) {
                BudgetBox b;
                b.id           = std::stoi(flds[1]);
                b.category     = decodeStr(flds[2]);
                b.monthlyLimit = std::stoll(flds[3]);
                b.notes        = decodeStr(flds[4]);
                d.boxes.push_back(b);
            }
        } catch (...) {}
    }
}

// ── ID helpers ────────────────────────────────────────────────────────────────

int nextTxnId (const AppData& d) { int m=0; for (const auto& x:d.txns)  m=std::max(m,x.id); return m+1; }
int nextGoalId(const AppData& d) { int m=0; for (const auto& x:d.goals) m=std::max(m,x.id); return m+1; }
int nextLoanId(const AppData& d) { int m=0; for (const auto& x:d.loans) m=std::max(m,x.id); return m+1; }
int nextTaxId (const AppData& d) { int m=0; for (const auto& x:d.taxes) m=std::max(m,x.id); return m+1; }
int nextBoxId (const AppData& d) { int m=0; for (const auto& x:d.boxes) m=std::max(m,x.id); return m+1; }

// ── Terminal helpers ──────────────────────────────────────────────────────────

void clearScreen() { std::cout << "\033[2J\033[H"; }

void pressEnter() {
    std::cout << DIM << "\nPress Enter to continue…" << RESET;
    std::cin.ignore(10000, '\n');
    std::cin.get();
}

void printHeader(const std::string& subtitle = "") {
    std::cout << BOLD << ACCENT
              << "╔══════════════════════════════════════════════╗\n"
              << "║    💰  Personal Finance Manager  v1.0        ║\n"
              << "╚══════════════════════════════════════════════╝\n"
              << RESET;
    if (!subtitle.empty())
        std::cout << BOLD << "  " << subtitle << "\n" << RESET;
}

void printSeparator() {
    std::cout << DIM << "  ──────────────────────────────────────────────\n" << RESET;
}

// ── Summary helpers ───────────────────────────────────────────────────────────

long long totalIncome(const AppData& d, const std::string& monthPrefix = "") {
    long long s = 0;
    for (const auto& t : d.txns)
        if (t.type == "income" && (monthPrefix.empty() || t.date.substr(0,7) == monthPrefix))
            s += t.amount;
    return s;
}

long long totalExpense(const AppData& d, const std::string& monthPrefix = "") {
    long long s = 0;
    for (const auto& t : d.txns)
        if (t.type == "expense" && (monthPrefix.empty() || t.date.substr(0,7) == monthPrefix))
            s += t.amount;
    return s;
}

long long netWorth(const AppData& d) {
    return totalIncome(d) - totalExpense(d);
}

// ══════════════════════════════════════════════════════════════════════════════
// DASHBOARD
// ══════════════════════════════════════════════════════════════════════════════

void showDashboard(const AppData& d) {
    clearScreen();
    printHeader("📊 Dashboard");

    std::string month = currentMonthStr();
    long long inc  = totalIncome(d);
    long long exp  = totalExpense(d);
    long long net  = inc - exp;
    long long mInc = totalIncome(d, month);
    long long mExp = totalExpense(d, month);

    std::cout << "\n";
    std::cout << BOLD << "  ── Net Worth ─────────────────────────────────\n" << RESET;
    std::string netColor = (net >= 0) ? SUCCESS : ERR;
    std::cout << "  " << netColor << BOLD << fmtMoney(net) << RESET << "  (all time)\n\n";

    std::cout << BOLD << "  ── This Month: " << month << " ──────────────────────\n" << RESET;
    std::cout << "  " << SUCCESS << "Income:   " << std::setw(18) << std::right << fmtMoneyC(mInc) << RESET << "\n";
    std::cout << "  " << ERR     << "Expenses: " << std::setw(18) << std::right << fmtMoneyC(mExp) << RESET << "\n";
    long long mNet = mInc - mExp;
    std::cout << "  " << (mNet>=0?SUCCESS:ERR) << "Balance:  " << std::setw(18) << std::right << fmtMoneyC(mNet) << RESET << "\n\n";

    // Goals snapshot
    std::cout << BOLD << "  ── Goals ─────────────────────────────────────\n" << RESET;
    int shown = 0;
    for (const auto& g : d.goals) {
        if (g.achieved) continue;
        int pct = (g.target > 0) ? (int)(g.saved * 100 / g.target) : 0;
        std::string bar = progressBar(pct, 16);
        std::cout << "  " << CYAN << std::setw(20) << std::left << g.name.substr(0,20) << RESET
                  << "  " << (pct==100?SUCCESS:YELLOW) << bar << RESET
                  << "  " << DIM << fmtMoneyC(g.saved) << " / " << fmtMoneyC(g.target) << RESET << "\n";
        shown++;
        if (shown >= 4) break;
    }
    if (shown == 0) std::cout << DIM << "  No active goals. Press 'G' from main menu.\n" << RESET;
    std::cout << "\n";

    // Active loans
    std::cout << BOLD << "  ── Active Loans ──────────────────────────────\n" << RESET;
    int lshown = 0;
    long long owedByMe = 0, owedToMe = 0;
    for (const auto& l : d.loans) {
        if (l.closed) continue;
        long long rem = l.principal - l.paid;
        if (l.direction == "borrowed") owedByMe += rem;
        else                           owedToMe  += rem;
        lshown++;
    }
    if (lshown == 0) {
        std::cout << DIM << "  No active loans.\n" << RESET;
    } else {
        std::cout << "  " << ERR     << "You owe:       " << fmtMoney(owedByMe) << RESET << "\n";
        std::cout << "  " << SUCCESS << "Owed to you:   " << fmtMoney(owedToMe) << RESET << "\n";
    }
    std::cout << "\n";

    // Budget boxes for this month
    std::cout << BOLD << "  ── Budget Boxes (" << month << ") ────────────────────\n" << RESET;
    if (d.boxes.empty()) {
        std::cout << DIM << "  No budget boxes configured.\n" << RESET;
    } else {
        for (const auto& b : d.boxes) {
            if (b.monthlyLimit == 0) continue;
            long long spent = 0;
            for (const auto& t : d.txns)
                if (t.type == "expense" && t.category == b.category && t.date.substr(0,7) == month)
                    spent += t.amount;
            int pct = (b.monthlyLimit > 0) ? (int)(spent * 100 / b.monthlyLimit) : 0;
            std::string color = (pct > 100) ? ERR : (pct > 80 ? WARN : SUCCESS);
            std::cout << "  " << std::setw(14) << std::left << b.category.substr(0,14)
                      << "  " << color << progressBar(std::min(pct,100), 12) << RESET
                      << "  " << DIM << fmtMoneyC(spent) << " / " << fmtMoneyC(b.monthlyLimit) << RESET;
            if (pct > 100) std::cout << "  " << ERR << BOLD << "OVER!" << RESET;
            std::cout << "\n";
        }
    }

    pressEnter();
}

// ══════════════════════════════════════════════════════════════════════════════
// TRANSACTIONS
// ══════════════════════════════════════════════════════════════════════════════

void printTxnList(const AppData& d, const std::string& filter = "all", const std::string& catFilter = "") {
    std::cout << "\n";
    const int limit = 30; int shown = 0;

    // Sort by date descending (most recent first)
    std::vector<const Transaction*> sorted;
    for (const auto& t : d.txns) sorted.push_back(&t);
    std::sort(sorted.begin(), sorted.end(), [](const Transaction* a, const Transaction* b){
        return a->date > b->date;
    });

    for (const Transaction* t : sorted) {
        if (filter == "income"  && t->type != "income")  continue;
        if (filter == "expense" && t->type != "expense") continue;
        if (!catFilter.empty() && t->category != catFilter) continue;

        std::string col = (t->type == "income") ? SUCCESS : ERR;
        std::string sign = (t->type == "income") ? "+" : "-";
        std::cout << DIM << "  " << std::setw(4) << t->id << RESET
                  << "  " << DIM << t->date << RESET
                  << "  " << col << sign << std::setw(18) << std::right << fmtMoneyC(t->amount) << RESET
                  << "  " << CYAN << std::setw(12) << std::left << t->category.substr(0,12) << RESET
                  << "  " << t->desc.substr(0, 28)
                  << (t->taxable ? DIM+"  [tax]"+RESET : "")
                  << "\n";
        if (++shown >= limit) {
            std::cout << DIM << "  … (showing last " << limit << "; use filter to narrow)\n" << RESET;
            break;
        }
    }
    if (shown == 0) std::cout << DIM << "  No transactions found.\n" << RESET;
    std::cout << "\n";
}

void addTransaction(AppData& d, const std::string& forceType = "") {
    Transaction t;
    t.id   = nextTxnId(d);
    t.date = todayStr();

    // Type
    if (!forceType.empty()) {
        t.type = forceType;
    } else {
        std::cout << "  Type (i=income / e=expense): ";
        char c; std::cin >> c; std::cin.ignore(10000,'\n');
        t.type = (c=='i') ? "income" : "expense";
    }

    std::cout << "  Amount (" << gCfg.currency << "): ";
    std::string amtStr; std::getline(std::cin, amtStr);
    t.amount = parseMoney(amtStr);
    if (t.amount <= 0) { std::cout << ERR << "Invalid amount.\n" << RESET; return; }

    std::cout << "  Category (e.g. salary/food/rent): ";
    std::getline(std::cin, t.category);
    if (t.category.empty()) t.category = "misc";

    std::cout << "  Description: ";
    std::getline(std::cin, t.desc);

    std::cout << "  Date [" << t.date << "]: ";
    std::string ds; std::getline(std::cin, ds);
    if (!ds.empty() && isValidDate(ds)) t.date = ds;

    std::cout << "  Tags (space-separated, optional): ";
    std::getline(std::cin, t.tags);

    std::cout << "  Taxable income? (y/N): ";
    char tc; std::cin >> tc; std::cin.ignore(10000,'\n');
    t.taxable = (tc=='y' || tc=='Y');

    std::cout << "  Notes (optional): ";
    std::getline(std::cin, t.notes);

    d.txns.push_back(t);
    saveAll(d);
    std::cout << SUCCESS << "  ✔ Transaction #" << t.id << " saved.\n" << RESET;
}

void editTransaction(AppData& d) {
    std::cout << "  Transaction ID to edit: ";
    int id; std::cin >> id; std::cin.ignore(10000,'\n');
    for (auto& t : d.txns) {
        if (t.id != id) continue;
        std::cout << "  Description [" << t.desc << "]: ";
        std::string s; std::getline(std::cin, s);
        if (!s.empty()) t.desc = s;

        std::cout << "  Amount [" << t.amount << "]: ";
        std::getline(std::cin, s);
        if (!s.empty()) t.amount = parseMoney(s);

        std::cout << "  Category [" << t.category << "]: ";
        std::getline(std::cin, s);
        if (!s.empty()) t.category = s;

        std::cout << "  Date [" << t.date << "]: ";
        std::getline(std::cin, s);
        if (!s.empty() && isValidDate(s)) t.date = s;

        std::cout << "  Notes [" << t.notes << "]: ";
        std::getline(std::cin, s);
        if (!s.empty()) t.notes = s;

        saveAll(d);
        std::cout << SUCCESS << "  ✔ Updated.\n" << RESET;
        return;
    }
    std::cout << ERR << "  ID not found.\n" << RESET;
}

void deleteTransaction(AppData& d) {
    std::cout << "  Transaction ID to delete: ";
    int id; std::cin >> id; std::cin.ignore(10000,'\n');
    if (gCfg.confirmDelete) {
        std::cout << WARN << "  Confirm delete #" << id << "? (y/N): " << RESET;
        char c; std::cin >> c; std::cin.ignore(10000,'\n');
        if (c != 'y' && c != 'Y') { std::cout << DIM << "  Cancelled.\n" << RESET; return; }
    }
    auto it = std::remove_if(d.txns.begin(), d.txns.end(), [id](const Transaction& t){ return t.id==id; });
    if (it == d.txns.end()) { std::cout << ERR << "  ID not found.\n" << RESET; return; }
    d.txns.erase(it, d.txns.end());
    saveAll(d);
    std::cout << SUCCESS << "  ✔ Deleted.\n" << RESET;
}

void txnScreen(AppData& d) {
    std::string filter = "all", catFilter = "";
    while (true) {
        clearScreen();
        printHeader("📒 Transactions");
        std::cout << DIM << "  Filter: " << filter
                  << (catFilter.empty() ? "" : "  Category: "+catFilter) << "\n" << RESET;
        printTxnList(d, filter, catFilter);

        // Summary line
        long long inc = totalIncome(d), exp = totalExpense(d);
        std::cout << SUCCESS << "  Total Income:   " << fmtMoney(inc) << RESET << "\n";
        std::cout << ERR     << "  Total Expenses: " << fmtMoney(exp) << RESET << "\n";
        std::cout << (inc-exp>=0?SUCCESS:ERR) << "  Balance:        " << fmtMoney(inc-exp) << RESET << "\n";

        std::cout << BOLD << "\n── Commands ──────────────────────────────────────\n" << RESET
                  << "  " << ACCENT << "i" << RESET << "  Add income\n"
                  << "  " << ACCENT << "e" << RESET << "  Add expense\n"
                  << "  " << ACCENT << "E" << RESET << "  Edit transaction\n"
                  << "  " << ACCENT << "d" << RESET << "  Delete transaction\n"
                  << "  " << ACCENT << "f" << RESET << "  Filter (all/income/expense)\n"
                  << "  " << ACCENT << "c" << RESET << "  Filter by category\n"
                  << "  " << ACCENT << "b" << RESET << "  Back\n"
                  << "────────────────────────────────────────────────\n"
                  << BOLD << "Enter command: " << RESET;

        char cmd; std::cin >> cmd; std::cin.ignore(10000,'\n');
        switch (cmd) {
            case 'i': addTransaction(d, "income");  break;
            case 'e': addTransaction(d, "expense"); break;
            case 'E': editTransaction(d);            break;
            case 'd': deleteTransaction(d);          break;
            case 'f': {
                std::cout << "  Filter (all/income/expense): ";
                std::getline(std::cin, filter);
                catFilter = "";
                break;
            }
            case 'c': {
                std::cout << "  Category name (empty to clear): ";
                std::getline(std::cin, catFilter);
                filter = "all";
                break;
            }
            case 'b': return;
            default:  std::cout << ERR << "  Unknown command.\n" << RESET;
        }
        pressEnter();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// GOALS
// ══════════════════════════════════════════════════════════════════════════════

void printGoalList(const AppData& d) {
    std::cout << "\n";
    bool any = false;
    for (const auto& g : d.goals) {
        int pct = (g.target > 0) ? (int)(g.saved * 100 / g.target) : 0;
        std::string col = g.achieved ? DIM : (pct >= 100 ? SUCCESS : YELLOW);
        std::cout << DIM << "  " << std::setw(3) << g.id << RESET << "  "
                  << col << BOLD << std::setw(22) << std::left << g.name.substr(0,22) << RESET
                  << "  " << (pct>=100?SUCCESS:YELLOW) << progressBar(std::min(pct,100), 16) << RESET
                  << "  " << DIM << fmtMoneyC(g.saved) << " / " << fmtMoneyC(g.target) << RESET;
        if (!g.deadline.empty()) {
            int dd = dateDaysDiff(g.deadline);
            std::string dcol = (dd < 0) ? ERR : (dd < 30 ? WARN : DIM);
            std::cout << "  " << dcol << "due:" << g.deadline << RESET;
        }
        if (g.achieved) std::cout << "  " << SUCCESS << "✔ ACHIEVED" << RESET;
        std::cout << "\n";
        any = true;
    }
    if (!any) std::cout << DIM << "  No goals yet. Press 'a' to add one.\n" << RESET;
    std::cout << "\n";
}

void addGoal(AppData& d) {
    Goal g;
    g.id = nextGoalId(d);
    std::cout << "  Goal name: ";
    std::getline(std::cin, g.name);
    if (g.name.empty()) return;

    std::cout << "  Target amount (" << gCfg.currency << "): ";
    std::string s; std::getline(std::cin, s);
    g.target = parseMoney(s);
    if (g.target <= 0) { std::cout << ERR << "  Invalid target.\n" << RESET; return; }

    std::cout << "  Already saved (" << gCfg.currency << ") [0]: ";
    std::getline(std::cin, s);
    g.saved = parseMoney(s);

    std::cout << "  Deadline (YYYY-MM-DD, optional): ";
    std::getline(std::cin, g.deadline);
    if (!isValidDate(g.deadline)) g.deadline = "";

    std::cout << "  Notes (optional): ";
    std::getline(std::cin, g.notes);

    d.goals.push_back(g);
    saveAll(d);
    std::cout << SUCCESS << "  ✔ Goal \"" << g.name << "\" created.\n" << RESET;
}

void depositGoal(AppData& d) {
    std::cout << "  Goal ID to deposit into: ";
    int id; std::cin >> id; std::cin.ignore(10000,'\n');
    for (auto& g : d.goals) {
        if (g.id != id) continue;
        std::cout << "  Amount to add (" << gCfg.currency << "): ";
        std::string s; std::getline(std::cin, s);
        long long amt = parseMoney(s);
        if (amt <= 0) { std::cout << ERR << "  Invalid.\n" << RESET; return; }
        g.saved += amt;
        if (g.saved >= g.target && !g.achieved) {
            g.achieved = true;
            std::cout << SUCCESS << BOLD << "  🎉 Goal \"" << g.name << "\" ACHIEVED!\n" << RESET;
        }
        saveAll(d);
        std::cout << SUCCESS << "  ✔ Deposited " << fmtMoney(amt) << " → total " << fmtMoney(g.saved) << "\n" << RESET;
        return;
    }
    std::cout << ERR << "  Goal ID not found.\n" << RESET;
}

void deleteGoal(AppData& d) {
    std::cout << "  Goal ID to delete: ";
    int id; std::cin >> id; std::cin.ignore(10000,'\n');
    auto it = std::remove_if(d.goals.begin(), d.goals.end(), [id](const Goal& g){ return g.id==id; });
    if (it == d.goals.end()) { std::cout << ERR << "  Not found.\n" << RESET; return; }
    d.goals.erase(it, d.goals.end());
    saveAll(d);
    std::cout << SUCCESS << "  ✔ Deleted.\n" << RESET;
}

void goalsScreen(AppData& d) {
    while (true) {
        clearScreen();
        printHeader("🎯 Goals");
        printGoalList(d);

        std::cout << BOLD << "── Commands ──────────────────────────────────────\n" << RESET
                  << "  " << ACCENT << "a" << RESET << "  Add new goal\n"
                  << "  " << ACCENT << "+" << RESET << "  Deposit into goal\n"
                  << "  " << ACCENT << "d" << RESET << "  Delete goal\n"
                  << "  " << ACCENT << "b" << RESET << "  Back\n"
                  << "────────────────────────────────────────────────\n"
                  << BOLD << "Enter command: " << RESET;

        char cmd; std::cin >> cmd; std::cin.ignore(10000,'\n');
        switch (cmd) {
            case 'a': addGoal(d);    break;
            case '+': depositGoal(d); break;
            case 'd': deleteGoal(d); break;
            case 'b': return;
            default:  std::cout << ERR << "  Unknown command.\n" << RESET;
        }
        pressEnter();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// LOANS
// ══════════════════════════════════════════════════════════════════════════════

void printLoanList(const AppData& d, bool showClosed = false) {
    std::cout << "\n";
    bool any = false;
    for (const auto& l : d.loans) {
        if (!showClosed && l.closed) continue;
        long long rem = l.principal - l.paid;
        int pct = (l.principal > 0) ? (int)(l.paid * 100 / l.principal) : 0;
        std::string dirCol = (l.direction == "borrowed") ? ERR : SUCCESS;
        std::string dirStr = (l.direction == "borrowed") ? "YOU OWE" : "OWED TO YOU";
        std::cout << DIM << "  " << std::setw(3) << l.id << RESET << "  "
                  << dirCol << std::setw(12) << dirStr << RESET
                  << "  " << BOLD << std::setw(16) << std::left << l.party.substr(0,16) << RESET
                  << "  " << progressBar(std::min(pct,100), 12)
                  << "  " << DIM << fmtMoneyC(l.paid) << " / " << fmtMoneyC(l.principal)
                  << "  rem:" << fmtMoneyC(rem) << RESET;
        if (!l.dueDate.empty()) {
            int dd = dateDaysDiff(l.dueDate);
            std::string dc = (dd < 0) ? ERR : (dd < 30 ? WARN : DIM);
            std::cout << "  " << dc << "due:" << l.dueDate << RESET;
        }
        if (l.closed) std::cout << "  " << DIM << "[closed]" << RESET;
        std::cout << "\n";
        any = true;
    }
    if (!any) std::cout << DIM << "  No loans found.\n" << RESET;
    std::cout << "\n";
}

void addLoan(AppData& d) {
    Loan l;
    l.id   = nextLoanId(d);
    l.date = todayStr();

    std::cout << "  Direction (b=borrowed by you / l=lent by you): ";
    char c; std::cin >> c; std::cin.ignore(10000,'\n');
    l.direction = (c=='b') ? "borrowed" : "lent";

    std::cout << "  Party (person / institution): ";
    std::getline(std::cin, l.party);

    std::cout << "  Principal amount (" << gCfg.currency << "): ";
    std::string s; std::getline(std::cin, s);
    l.principal = parseMoney(s);
    if (l.principal <= 0) { std::cout << ERR << "  Invalid.\n" << RESET; return; }

    std::cout << "  Already paid/received [0]: ";
    std::getline(std::cin, s);
    l.paid = parseMoney(s);

    std::cout << "  Date [" << l.date << "]: ";
    std::getline(std::cin, s);
    if (!s.empty() && isValidDate(s)) l.date = s;

    std::cout << "  Due date (YYYY-MM-DD, optional): ";
    std::getline(std::cin, l.dueDate);
    if (!isValidDate(l.dueDate)) l.dueDate = "";

    std::cout << "  Notes (optional): ";
    std::getline(std::cin, l.notes);

    d.loans.push_back(l);
    saveAll(d);
    std::cout << SUCCESS << "  ✔ Loan #" << l.id << " recorded.\n" << RESET;
}

void payLoan(AppData& d) {
    std::cout << "  Loan ID to record payment: ";
    int id; std::cin >> id; std::cin.ignore(10000,'\n');
    for (auto& l : d.loans) {
        if (l.id != id) continue;
        std::cout << "  Payment amount (" << gCfg.currency << "): ";
        std::string s; std::getline(std::cin, s);
        long long amt = parseMoney(s);
        if (amt <= 0) { std::cout << ERR << "  Invalid.\n" << RESET; return; }
        l.paid += amt;
        if (l.paid >= l.principal) {
            l.closed = true;
            std::cout << SUCCESS << BOLD << "  ✔ Loan fully settled!\n" << RESET;
        }
        saveAll(d);
        std::cout << SUCCESS << "  ✔ Payment recorded. Remaining: " << fmtMoney(l.principal - l.paid) << "\n" << RESET;
        return;
    }
    std::cout << ERR << "  Loan ID not found.\n" << RESET;
}

void loansScreen(AppData& d) {
    bool showClosed = false;
    while (true) {
        clearScreen();
        printHeader("🤝 Loans");
        std::cout << DIM << "  Showing: " << (showClosed ? "all" : "active only") << "\n" << RESET;
        printLoanList(d, showClosed);

        // Totals
        long long owedByMe = 0, owedToMe = 0;
        for (const auto& l : d.loans) {
            if (l.closed) continue;
            long long rem = l.principal - l.paid;
            if (l.direction == "borrowed") owedByMe += rem;
            else                           owedToMe  += rem;
        }
        std::cout << ERR     << "  You owe:     " << fmtMoney(owedByMe) << RESET << "\n";
        std::cout << SUCCESS << "  Owed to you: " << fmtMoney(owedToMe) << RESET << "\n\n";

        std::cout << BOLD << "── Commands ──────────────────────────────────────\n" << RESET
                  << "  " << ACCENT << "a" << RESET << "  Add loan\n"
                  << "  " << ACCENT << "p" << RESET << "  Record payment\n"
                  << "  " << ACCENT << "c" << RESET << "  Toggle show closed\n"
                  << "  " << ACCENT << "b" << RESET << "  Back\n"
                  << "────────────────────────────────────────────────\n"
                  << BOLD << "Enter command: " << RESET;

        char cmd; std::cin >> cmd; std::cin.ignore(10000,'\n');
        switch (cmd) {
            case 'a': addLoan(d);        break;
            case 'p': payLoan(d);        break;
            case 'c': showClosed = !showClosed; continue;
            case 'b': return;
            default:  std::cout << ERR << "  Unknown command.\n" << RESET;
        }
        pressEnter();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// TAXES
// ══════════════════════════════════════════════════════════════════════════════

void printTaxList(const AppData& d) {
    std::cout << "\n";
    if (d.taxes.empty()) {
        std::cout << DIM << "  No tax records yet.\n" << RESET;
        std::cout << "\n";
        return;
    }
    std::cout << "  " << BOLD
              << std::setw(6)  << "Year"
              << std::setw(22) << "Taxable Income"
              << std::setw(22) << "Est. Tax"
              << std::setw(22) << "Paid Tax"
              << std::setw(16) << "Balance"
              << RESET << "\n";
    printSeparator();
    for (const auto& r : d.taxes) {
        long long bal = r.estimatedTax - r.paidTax;
        std::string bCol = (bal > 0) ? ERR : (bal < 0 ? SUCCESS : DIM);
        std::cout << "  "
                  << std::setw(6)  << r.year
                  << std::setw(22) << fmtMoneyC(r.taxableIncome)
                  << std::setw(22) << fmtMoneyC(r.estimatedTax)
                  << std::setw(22) << fmtMoneyC(r.paidTax)
                  << "  " << bCol << fmtMoney(bal) << (bal>0?" (still owe)":bal<0?" (overpaid)":"") << RESET
                  << "\n";
    }
    std::cout << "\n";
}

void addTaxRecord(AppData& d) {
    TaxRecord r;
    r.id = nextTaxId(d);

    std::cout << "  Year (e.g. 1403): ";
    std::cin >> r.year; std::cin.ignore(10000,'\n');

    // auto-fill taxable income from transactions that year
    std::string yearStr = std::to_string(r.year);
    long long autoTaxable = 0;
    for (const auto& t : d.txns)
        if (t.taxable && t.type == "income" && t.date.substr(0,4) == yearStr)
            autoTaxable += t.amount;

    if (autoTaxable > 0)
        std::cout << DIM << "  Auto-detected taxable income for " << r.year << ": " << fmtMoney(autoTaxable) << "\n" << RESET;

    std::cout << "  Taxable income [" << autoTaxable << "]: ";
    std::string s; std::getline(std::cin, s);
    r.taxableIncome = s.empty() ? autoTaxable : parseMoney(s);

    // Estimate based on rate
    long long estAuto = r.taxableIncome * gCfg.taxRatePct / 100;
    std::cout << "  Estimated tax [" << fmtMoney(estAuto) << " at " << gCfg.taxRatePct << "%]: ";
    std::getline(std::cin, s);
    r.estimatedTax = s.empty() ? estAuto : parseMoney(s);

    std::cout << "  Tax already paid [0]: ";
    std::getline(std::cin, s);
    r.paidTax = s.empty() ? 0 : parseMoney(s);

    std::cout << "  Notes: ";
    std::getline(std::cin, r.notes);

    d.taxes.push_back(r);
    saveAll(d);
    std::cout << SUCCESS << "  ✔ Tax record for " << r.year << " saved.\n" << RESET;
}

void recordTaxPayment(AppData& d) {
    std::cout << "  Tax record ID to update: ";
    int id; std::cin >> id; std::cin.ignore(10000,'\n');
    for (auto& r : d.taxes) {
        if (r.id != id) continue;
        std::cout << "  Additional payment (" << gCfg.currency << "): ";
        std::string s; std::getline(std::cin, s);
        long long amt = parseMoney(s);
        r.paidTax += amt;
        saveAll(d);
        long long bal = r.estimatedTax - r.paidTax;
        std::string bMsg = (bal>0) ? "Still owe: "+fmtMoney(bal) : (bal<0 ? "Overpaid: "+fmtMoney(-bal) : "Fully paid!");
        std::cout << SUCCESS << "  ✔ Recorded. " << bMsg << "\n" << RESET;
        return;
    }
    std::cout << ERR << "  ID not found.\n" << RESET;
}

void taxScreen(AppData& d) {
    while (true) {
        clearScreen();
        printHeader("🧾 Tax Records");
        printTaxList(d);

        std::cout << DIM << "  Tax rate: " << gCfg.taxRatePct << "% (change in Settings)\n\n" << RESET;

        std::cout << BOLD << "── Commands ──────────────────────────────────────\n" << RESET
                  << "  " << ACCENT << "a" << RESET << "  Add tax record (year)\n"
                  << "  " << ACCENT << "p" << RESET << "  Record tax payment\n"
                  << "  " << ACCENT << "b" << RESET << "  Back\n"
                  << "────────────────────────────────────────────────\n"
                  << BOLD << "Enter command: " << RESET;

        char cmd; std::cin >> cmd; std::cin.ignore(10000,'\n');
        switch (cmd) {
            case 'a': addTaxRecord(d);      break;
            case 'p': recordTaxPayment(d);  break;
            case 'b': return;
            default:  std::cout << ERR << "  Unknown command.\n" << RESET;
        }
        pressEnter();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// BUDGET BOXES
// ══════════════════════════════════════════════════════════════════════════════

void printBoxList(const AppData& d) {
    std::string month = currentMonthStr();
    std::cout << "\n  " << BOLD << "Envelope Budgets — " << month << "\n\n" << RESET;

    if (d.boxes.empty()) {
        std::cout << DIM << "  No budget boxes. Press 'a' to add one.\n" << RESET;
        std::cout << "\n";
        return;
    }

    long long totalBudget = 0, totalSpent = 0;
    for (const auto& b : d.boxes) {
        long long spent = 0;
        for (const auto& t : d.txns)
            if (t.type == "expense" && t.category == b.category && t.date.substr(0,7) == month)
                spent += t.amount;

        int pct = (b.monthlyLimit > 0) ? (int)(spent * 100 / b.monthlyLimit) : 0;
        long long rem = b.monthlyLimit - spent;
        std::string col = (pct > 100) ? ERR : (pct > 80 ? WARN : SUCCESS);

        std::cout << DIM << "  " << std::setw(3) << b.id << RESET
                  << "  " << CYAN << std::setw(14) << std::left << b.category.substr(0,14) << RESET
                  << "  " << col << progressBar(std::min(pct,100), 14) << RESET
                  << "  spent:" << fmtMoneyC(spent)
                  << "  limit:" << fmtMoneyC(b.monthlyLimit)
                  << "  " << (rem>=0 ? SUCCESS : ERR)
                  << (rem>=0 ? "rem:" : "over:")
                  << fmtMoneyC(rem >= 0 ? rem : -rem) << RESET;
        if (pct > 100) std::cout << "  " << ERR << BOLD << "⚠ OVER BUDGET" << RESET;
        std::cout << "\n";

        totalBudget += b.monthlyLimit;
        totalSpent  += spent;
    }
    printSeparator();
    std::cout << "  " << std::setw(17) << " "
              << "  Total budget: " << fmtMoneyC(totalBudget)
              << "  Spent: " << fmtMoneyC(totalSpent)
              << "  " << (totalBudget-totalSpent>=0?SUCCESS:ERR)
              << "Remaining: " << fmtMoneyC(totalBudget-totalSpent) << RESET << "\n\n";
}

void addBudgetBox(AppData& d) {
    BudgetBox b;
    b.id = nextBoxId(d);

    std::cout << "  Category name: ";
    std::getline(std::cin, b.category);
    if (b.category.empty()) return;

    std::cout << "  Monthly limit (" << gCfg.currency << "): ";
    std::string s; std::getline(std::cin, s);
    b.monthlyLimit = parseMoney(s);

    std::cout << "  Notes (optional): ";
    std::getline(std::cin, b.notes);

    d.boxes.push_back(b);
    saveAll(d);
    std::cout << SUCCESS << "  ✔ Budget box \"" << b.category << "\" created.\n" << RESET;
}

void editBudgetBox(AppData& d) {
    std::cout << "  Box ID to edit: ";
    int id; std::cin >> id; std::cin.ignore(10000,'\n');
    for (auto& b : d.boxes) {
        if (b.id != id) continue;
        std::cout << "  New monthly limit [" << b.monthlyLimit << "]: ";
        std::string s; std::getline(std::cin, s);
        if (!s.empty()) b.monthlyLimit = parseMoney(s);
        saveAll(d);
        std::cout << SUCCESS << "  ✔ Updated.\n" << RESET;
        return;
    }
    std::cout << ERR << "  ID not found.\n" << RESET;
}

void boxesScreen(AppData& d) {
    while (true) {
        clearScreen();
        printHeader("📦 Budget Boxes");
        printBoxList(d);

        std::cout << BOLD << "── Commands ──────────────────────────────────────\n" << RESET
                  << "  " << ACCENT << "a" << RESET << "  Add budget box\n"
                  << "  " << ACCENT << "e" << RESET << "  Edit box limit\n"
                  << "  " << ACCENT << "b" << RESET << "  Back\n"
                  << "────────────────────────────────────────────────\n"
                  << BOLD << "Enter command: " << RESET;

        char cmd; std::cin >> cmd; std::cin.ignore(10000,'\n');
        switch (cmd) {
            case 'a': addBudgetBox(d);  break;
            case 'e': editBudgetBox(d); break;
            case 'b': return;
            default:  std::cout << ERR << "  Unknown command.\n" << RESET;
        }
        pressEnter();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
// REPORTS
// ══════════════════════════════════════════════════════════════════════════════

void showReport(const AppData& d) {
    clearScreen();
    printHeader("📈 Monthly Reports");

    // Collect all months that have transactions
    std::set<std::string> months;
    for (const auto& t : d.txns) months.insert(t.date.substr(0,7));

    if (months.empty()) {
        std::cout << DIM << "\n  No transactions recorded yet.\n" << RESET;
        pressEnter();
        return;
    }

    std::cout << "\n  " << BOLD
              << std::setw(10) << "Month"
              << std::setw(22) << "Income"
              << std::setw(22) << "Expenses"
              << std::setw(22) << "Balance"
              << RESET << "\n";
    printSeparator();

    long long grandInc = 0, grandExp = 0;
    for (auto it = months.rbegin(); it != months.rend(); ++it) {
        const std::string& m = *it;
        long long inc = totalIncome(d, m);
        long long exp = totalExpense(d, m);
        long long bal = inc - exp;
        std::string bCol = (bal >= 0) ? SUCCESS : ERR;
        std::cout << "  " << std::setw(10) << m
                  << std::setw(22) << fmtMoneyC(inc)
                  << std::setw(22) << fmtMoneyC(exp)
                  << "  " << bCol << fmtMoney(bal) << RESET << "\n";
        grandInc += inc; grandExp += exp;
    }
    printSeparator();
    long long grandBal = grandInc - grandExp;
    std::cout << "  " << BOLD
              << std::setw(10) << "TOTAL"
              << std::setw(22) << fmtMoneyC(grandInc)
              << std::setw(22) << fmtMoneyC(grandExp)
              << "  " << (grandBal>=0?SUCCESS:ERR) << fmtMoneyC(grandBal) << RESET << "\n\n";

    // Category breakdown
    std::cout << BOLD << "  Top Expense Categories (all time)\n" << RESET;
    std::map<std::string, long long> catTotals;
    for (const auto& t : d.txns)
        if (t.type == "expense") catTotals[t.category] += t.amount;

    std::vector<std::pair<long long,std::string>> ranked;
    for (const auto& [cat, total] : catTotals) ranked.push_back({total, cat});
    std::sort(ranked.rbegin(), ranked.rend());

    int ri = 0;
    for (const auto& [total, cat] : ranked) {
        int pct = (grandExp > 0) ? (int)(total * 100 / grandExp) : 0;
        std::cout << "  " << std::setw(16) << std::left << cat.substr(0,16)
                  << "  " << progressBar(pct, 16)
                  << "  " << fmtMoney(total) << "\n";
        if (++ri >= 8) break;
    }

    pressEnter();
}

// ══════════════════════════════════════════════════════════════════════════════
// EXPORT
// ══════════════════════════════════════════════════════════════════════════════

void exportReport(const AppData& d) {
    std::cout << "  Export filename [finance_report.txt]: ";
    std::cin.ignore(10000,'\n');
    std::string fname; std::getline(std::cin, fname);
    if (fname.empty()) fname = "finance_report.txt";

    std::ofstream f(fname);
    if (!f.is_open()) { std::cout << ERR << "  Cannot open file.\n" << RESET; return; }

    f << "Personal Finance Report — " << todayStr() << "\n";
    f << std::string(60, '=') << "\n\n";

    f << "NET WORTH: " << fmtMoneyC(netWorth(d)) << "\n\n";

    f << "TRANSACTIONS\n" << std::string(40,'-') << "\n";
    std::vector<const Transaction*> sorted;
    for (const auto& t : d.txns) sorted.push_back(&t);
    std::sort(sorted.begin(), sorted.end(), [](const Transaction* a, const Transaction* b){ return a->date > b->date; });
    for (const Transaction* t : sorted)
        f << t->date << "  " << (t->type=="income"?"+":"-") << fmtMoneyC(t->amount)
          << "  " << t->category << "  " << t->desc << "\n";

    f << "\nGOALS\n" << std::string(40,'-') << "\n";
    for (const auto& g : d.goals)
        f << g.name << "  " << fmtMoneyC(g.saved) << "/" << fmtMoneyC(g.target)
          << (g.achieved?" [ACHIEVED]":"") << "\n";

    f << "\nLOANS\n" << std::string(40,'-') << "\n";
    for (const auto& l : d.loans)
        f << l.direction << "  " << l.party << "  principal:" << fmtMoneyC(l.principal)
          << "  paid:" << fmtMoneyC(l.paid) << (l.closed?" [closed]":"") << "\n";

    f << "\nTAX RECORDS\n" << std::string(40,'-') << "\n";
    for (const auto& r : d.taxes)
        f << r.year << "  taxable:" << fmtMoneyC(r.taxableIncome)
          << "  est:" << fmtMoneyC(r.estimatedTax)
          << "  paid:" << fmtMoneyC(r.paidTax) << "\n";

    std::cout << SUCCESS << "  ✔ Exported to " << fname << "\n" << RESET;
}

// ══════════════════════════════════════════════════════════════════════════════
// SETTINGS
// ══════════════════════════════════════════════════════════════════════════════

void settingsScreen() {
    while (true) {
        clearScreen();
        printHeader("⚙  Settings");
        std::cout << "\n"
                  << "  " << ACCENT << "1" << RESET << "  Data file path\n"
                  << "       " << DIM << gCfg.dataPath << RESET << "\n\n"
                  << "  " << ACCENT << "2" << RESET << "  Theme\n"
                  << "       " << DIM << gCfg.theme << RESET << "  (default / solarized / nord / dracula / mono)\n\n"
                  << "  " << ACCENT << "3" << RESET << "  Currency symbol\n"
                  << "       " << DIM << gCfg.currency << RESET << "\n\n"
                  << "  " << ACCENT << "4" << RESET << "  Tax rate (%)\n"
                  << "       " << DIM << gCfg.taxRatePct << "%" << RESET << "\n\n"
                  << "  " << ACCENT << "5" << RESET << "  Confirm before delete\n"
                  << "       " << DIM << (gCfg.confirmDelete ? "yes" : "no") << RESET << "\n\n"
                  << "  " << ACCENT << "6" << RESET << "  Login PIN\n"
                  << "       " << DIM << (gCfg.loginEnabled ? "enabled" : "disabled") << RESET << "\n\n"
                  << "  " << ACCENT << "7" << RESET << "  Show Toman alongside Rials  (IRR dual display)\n"
                  << "       " << DIM << (gCfg.showToman ? "on  — e.g. \xEF\xB7\xBC""1,000,000  (100,000 T)" : "off — e.g. \xEF\xB7\xBC""1,000,000") << RESET << "\n\n"
                  << "  " << ACCENT << "b" << RESET << "  Back\n"
                  << BOLD << "\nEnter option: " << RESET;

        char cmd; std::cin >> cmd; std::cin.ignore(10000,'\n');

        if (cmd == '1') {
            std::cout << "  New data path [" << gCfg.dataPath << "]: ";
            std::string s; std::getline(std::cin, s);
            if (!s.empty()) gCfg.dataPath = s;
            saveConfig();
            std::cout << SUCCESS << "  Saved. Restart to load from new path.\n" << RESET;
            pressEnter();
        } else if (cmd == '2') {
            std::cout << "  Theme (default/solarized/nord/dracula/mono): ";
            std::string s; std::getline(std::cin, s);
            if (s=="default"||s=="solarized"||s=="nord"||s=="dracula"||s=="mono") {
                gCfg.theme = s;
                gTheme = makeTheme(s);
                saveConfig();
                std::cout << SUCCESS << "  Theme set to \"" << s << "\".\n" << RESET;
            } else {
                std::cout << ERR << "  Unknown theme.\n" << RESET;
            }
            pressEnter();
        } else if (cmd == '3') {
            std::cout << "  Currency symbol (e.g. $ / € / ﷼): ";
            std::string s; std::getline(std::cin, s);
            if (!s.empty()) gCfg.currency = s;
            saveConfig();
            std::cout << SUCCESS << "  Saved.\n" << RESET;
            pressEnter();
        } else if (cmd == '4') {
            std::cout << "  Tax rate % (integer, e.g. 10): ";
            int r; std::cin >> r; std::cin.ignore(10000,'\n');
            if (r >= 0 && r <= 100) { gCfg.taxRatePct = r; saveConfig(); std::cout << SUCCESS << "  Saved.\n" << RESET; }
            else std::cout << ERR << "  Invalid rate.\n" << RESET;
            pressEnter();
        } else if (cmd == '5') {
            gCfg.confirmDelete = !gCfg.confirmDelete;
            saveConfig();
            std::cout << SUCCESS << "  Confirm delete: " << (gCfg.confirmDelete?"yes":"no") << "\n" << RESET;
            pressEnter();
        } else if (cmd == '6') {
            if (gCfg.loginEnabled) {
                std::cout << "  Disable login? (y/N): ";
                char c; std::cin >> c; std::cin.ignore(10000,'\n');
                if (c=='y'||c=='Y') setupPin(true);
            } else {
                setupPin(false);
            }
            pressEnter();
        } else if (cmd == '7') {
            gCfg.showToman = !gCfg.showToman;
            saveConfig();
            if (gCfg.showToman)
                std::cout << SUCCESS << "  Toman display ON — amounts shown as: "
                          << gCfg.currency << "1,000,000  (100,000 T)\n" << RESET;
            else
                std::cout << SUCCESS << "  Toman display OFF — amounts shown as: "
                          << gCfg.currency << "1,000,000\n" << RESET;
            pressEnter();
        } else if (cmd == 'b') {
            return;
        } else {
            std::cout << ERR << "  Unknown option.\n" << RESET;
            pressEnter();
        }
    }
}

// ── Auth implementations (need Config) ───────────────────────────────────────

bool loginScreen() {
    std::string stored = loadAuth();
    if (stored.empty()) return true;
    clearScreen();
    printHeader("🔐 Login");
    std::cout << "\n";
    for (int attempt = 1; attempt <= 3; attempt++) {
        std::string pin = readPin("  Enter PIN: ");
        if (hashPin(pin) == stored) {
            std::cout << SUCCESS << "  ✔ Access granted.\n" << RESET;
            return true;
        }
        if (attempt < 3)
            std::cout << ERR << "  ✘ Wrong PIN. " << (3-attempt) << " attempt(s) left.\n" << RESET;
    }
    std::cout << ERR << BOLD << "\n  Too many failed attempts. Bye.\n" << RESET;
    return false;
}

void setupPin(bool disable) {
    if (disable) {
        gCfg.loginEnabled = false;
        saveConfig();
        remove(gCfg.authPath.c_str());
        std::cout << SUCCESS << "  Login disabled.\n" << RESET;
        return;
    }
    std::string pin1 = readPin("  New PIN: ");
    std::string pin2 = readPin("  Confirm PIN: ");
    if (pin1 != pin2) { std::cout << ERR << "  PINs don't match.\n" << RESET; return; }
    if (pin1.empty()) { std::cout << ERR << "  PIN cannot be empty.\n" << RESET; return; }
    saveAuth(hashPin(pin1));
    gCfg.loginEnabled = true;
    saveConfig();
    std::cout << SUCCESS << "  PIN set. Login enabled.\n" << RESET;
}

// ══════════════════════════════════════════════════════════════════════════════
// MAIN MENU
// ══════════════════════════════════════════════════════════════════════════════

void mainMenu(AppData& d) {
    while (true) {
        clearScreen();
        printHeader();

        std::string month = currentMonthStr();
        long long mInc = totalIncome(d, month);
        long long mExp = totalExpense(d, month);
        long long mNet = mInc - mExp;
        long long nw   = netWorth(d);

        // Quick stats bar
        std::cout << "\n"
                  << "  " << DIM << "Today: " << todayStr()
                  << "   Theme: " << gCfg.theme
                  << "   Currency: " << gCfg.currency << RESET << "\n\n";

        std::cout << "  " << SUCCESS << "Net Worth:   " << std::setw(22) << std::right << fmtMoney(nw) << RESET << "\n";
        std::cout << "  " << (mNet>=0?SUCCESS:ERR) << "This Month:  "
                  << std::setw(22) << std::right << fmtMoney(mNet) << RESET
                  << DIM << "  (in:" << fmtMoneyC(mInc) << " out:" << fmtMoneyC(mExp) << ")" << RESET << "\n\n";

        // Warn about loans due soon
        for (const auto& l : d.loans) {
            if (l.closed) continue;
            int dd = dateDaysDiff(l.dueDate);
            if (!l.dueDate.empty() && dd >= 0 && dd <= 14) {
                std::string dirStr = (l.direction=="borrowed") ? "You owe" : "Collect from";
                std::cout << WARN << BOLD << "  ⚠ Loan due in " << dd << " days: "
                          << dirStr << " " << l.party << " — " << fmtMoneyC(l.principal-l.paid) << RESET << "\n";
            }
        }

        // Warn over-budget boxes
        for (const auto& b : d.boxes) {
            if (b.monthlyLimit == 0) continue;
            long long spent = 0;
            for (const auto& t : d.txns)
                if (t.type=="expense" && t.category==b.category && t.date.substr(0,7)==month)
                    spent += t.amount;
            if (spent > b.monthlyLimit)
                std::cout << ERR << BOLD << "  ⚠ Budget box \"" << b.category << "\" over limit! "
                          << fmtMoneyC(spent) << " / " << fmtMoneyC(b.monthlyLimit) << RESET << "\n";
        }

        std::cout << "\n"
                  << BOLD << "── Main Menu ─────────────────────────────────────\n" << RESET
                  << "  " << ACCENT << "D" << RESET << "  Dashboard\n"
                  << "  " << ACCENT << "T" << RESET << "  Transactions  (income & expenses)\n"
                  << "  " << ACCENT << "G" << RESET << "  Goals         (savings targets)\n"
                  << "  " << ACCENT << "L" << RESET << "  Loans         (borrowed & lent)\n"
                  << "  " << ACCENT << "X" << RESET << "  Tax Records\n"
                  << "  " << ACCENT << "B" << RESET << "  Budget Boxes  (envelope budgeting)\n"
                  << "  " << ACCENT << "R" << RESET << "  Monthly Report\n"
                  << "  " << ACCENT << "E" << RESET << "  Export to text file\n"
                  << "  " << ACCENT << "S" << RESET << "  Settings\n"
                  << "  " << ACCENT << "q" << RESET << "  Quit\n"
                  << "──────────────────────────────────────────────────\n"
                  << BOLD << "Enter command: " << RESET;

        char cmd; std::cin >> cmd; std::cin.ignore(10000,'\n');
        switch (cmd) {
            case 'D': showDashboard(d);                  break;
            case 'T': txnScreen(d);                      break;
            case 'G': goalsScreen(d);                    break;
            case 'L': loansScreen(d);                    break;
            case 'X': taxScreen(d);                      break;
            case 'B': boxesScreen(d);                    break;
            case 'R': showReport(d);                     break;
            case 'E': exportReport(d); pressEnter();     break;
            case 'S': settingsScreen();                  break;
            case 'q':
                std::cout << ACCENT << "\nStay financially healthy! 💪\n" << RESET;
                return;
            default:
                std::cout << ERR << "  Unknown command.\n" << RESET;
                pressEnter();
        }
    }
}

// ── Main ──────────────────────────────────────────────────────────────────────

int main() {
    loadConfig();
    gTheme = makeTheme(gCfg.theme);

    if (gCfg.loginEnabled) {
        if (!loginScreen()) return 1;
    }

    AppData data;
    loadAll(data);

    clearScreen();
    printHeader();
    std::cout << "\n"
              << DIM << "  Data:   " << gCfg.dataPath << "\n"
              << "  Today:  " << todayStr() << "\n"
              << "  Theme:  " << gCfg.theme << "\n"
              << "  Currency: " << gCfg.currency << "\n" << RESET;

    // First-run hint
    if (data.txns.empty() && data.goals.empty()) {
        std::cout << "\n" << CYAN << "  👋 Welcome! Start by pressing D (Dashboard) or T (Transactions).\n" << RESET;
    }

    pressEnter();
    mainMenu(data);
    return 0;
}