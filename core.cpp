#include "core.h"
#include <fstream>
#include <sstream>
#include <cmath>
#include <cctype>
#include <cassert>
#include <filesystem>
using namespace std;

const double PI = acos(-1.0);
const string ITEMS_FILE = "items.txt";

const vector<Ingredient> INGREDIENTS = {
    {"water", 1.0},
    {"creatine", 0.8},
    {"protein powder", 0.42},
    {"sugar", 0.85},
    {"salt", 1.2},
    {"flour", 0.53},
    {"rice (uncooked)", 0.85},
};

// ---------- Math (Phase 1) ----------
//1 cm³ = 1 mL
//cylinder volume = π·r²·h (careful: r is the radius, not the diameter)
//fill height = mL / (π·r²)

double containerTotalVolML(const Container& c){
    return PI * pow(c.innerDiameterCM / 2, 2) * c.heightCM;
}

double fillHeight(const Container& c, double ml){
    return ml / (PI * pow(c.innerDiameterCM / 2, 2));
}

double gramToMLIngredient(double grams, double density){
    return grams / density;
}

// How many mL one of this unit holds. 0 means unknown unit.
double mlPerUnit(const string& unit){
    if(unit == "ml")   return 1.0;
    if(unit == "tsp")  return 4.929;
    if(unit == "tbsp") return 14.787;
    if(unit == "cup")  return 236.588;
    return 0;
}

// Replaces the 9-branch converter: anything -> mL -> anything.
// Units must be valid (check mlPerUnit(u) > 0 first).
double convert(double amount, const string& from, const string& to){
    return amount * mlPerUnit(from) / mlPerUnit(to);
}

// ---------- Saved items (Phase 2) ----------
// File format, one item per line: name|diameterCM|heightCM

vector<Container> loadItems(){
    vector<Container> items;
    ifstream in(ITEMS_FILE);
    string line;
    while(getline(in, line)){
        stringstream ss(line);
        Container c;
        string d, h;
        if(getline(ss, c.name, '|') && getline(ss, d, '|') && getline(ss, h)){
            try{
                c.innerDiameterCM = stod(d);
                c.heightCM = stod(h);
                if(c.innerDiameterCM > 0 && c.heightCM > 0) items.push_back(c);
            } catch(...){
                // skip a damaged line instead of crashing
            }
        }
    }
    return items;
}

bool saveItem(const Container& c){
    ofstream out(ITEMS_FILE, ios::app);
    if(!out) return false;
    out << c.name << '|' << c.innerDiameterCM << '|' << c.heightCM << '\n';
    return bool(out);
}

bool deleteSavedItem(const Container& c){
    vector<Container> items = loadItems();
    for(size_t i = 0; i < items.size(); i++){
        const Container& x = items[i];
        if(x.name == c.name && fabs(x.innerDiameterCM - c.innerDiameterCM) < 1e-4 && fabs(x.heightCM - c.heightCM) < 1e-4){
            items.erase(items.begin() + i);
            // write a new file first, then swap it in, so a crash mid-write can't wipe the history
            string tmp = ITEMS_FILE + ".tmp";
            {
                ofstream out(tmp, ios::trunc);
                for(const Container& k : items)
                    out << k.name << '|' << k.innerDiameterCM << '|' << k.heightCM << '\n';
                if(!out) return false;
            }
            error_code ec;
            filesystem::rename(tmp, ITEMS_FILE, ec);
            return !ec;
        }
    }
    return false;
}

// whole number plus a quarter fraction: 1.25 -> "1¼", 0.5 -> "½"
static string quarters(double v){
    int q = (int)round(v * 4);
    static const char* frac[] = {"", "¼", "½", "¾"};
    string whole = q / 4 ? to_string(q / 4) : "";
    return whole + frac[q % 4];
}

string kitchenAmount(double ml){
    if(ml >= mlPerUnit("cup") / 4){
        double cups = convert(ml, "ml", "cup");
        return quarters(cups) + (round(cups * 4) <= 4 ? " cup" : " cups");
    }
    double tsp = convert(ml, "ml", "tsp");
    int q = (int)round(tsp * 4);              // whole job in quarter-teaspoons
    if(q == 0) return "a pinch (under ¼ tsp)";
    if(q < 12) return quarters(q / 4.0) + " tsp";
    string s = to_string(q / 12) + " tbsp";   // 12 quarter-tsp = 1 tbsp
    if(q % 12) s += " + " + quarters((q % 12) / 4.0) + " tsp";
    return s;
}

string toLower(string s){
    for(char& ch : s) ch = tolower((unsigned char)ch);
    return s;
}

// ---------- Self-checks ----------

static bool near(double a, double b){ return fabs(a - b) < 0.01; }

void runSelfChecks(){
    Container bottle{"test bottle", 8, 20};
    assert(near(containerTotalVolML(bottle), 1005.31));
    assert(near(fillHeight(bottle, 500), 9.947));
    assert(near(gramToMLIngredient(5, 0.8), 6.25));
    assert(near(convert(1, "tsp", "ml"), 4.929));
    assert(near(convert(14.787, "ml", "tbsp"), 1));
    assert(near(convert(3, "tsp", "tbsp"), 1));
    assert(near(convert(1, "tbsp", "tsp"), 3));
    assert(near(convert(1, "cup", "ml"), 236.588));
    assert(mlPerUnit("ml ") == 0);
    assert(kitchenAmount(6.25) == "1¼ tsp");          // 5 g creatine
    assert(kitchenAmount(0.5) == "a pinch (under ¼ tsp)");
    assert(kitchenAmount(14.787) == "1 tbsp");
    assert(kitchenAmount(20) == "1 tbsp + 1 tsp");
    assert(kitchenAmount(236.588) == "1 cup");
    assert(kitchenAmount(473.176) == "2 cups");
    assert(kitchenAmount(100) == "½ cup");
    (void)bottle; // silences "unused" if asserts are compiled out in release builds
}
