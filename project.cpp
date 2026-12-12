#include <iostream>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <iomanip>
#include "core.h"
using namespace std;

// ---------- Input helpers ----------

string readLine(const string& prompt){
    cout << prompt;
    string s;
    if(!getline(cin, s)) exit(0); // input closed (Ctrl+Z): quit cleanly
    return s;
}

double readPositive(const string& prompt){
    while(true){
        string s = readLine(prompt);
        try{
            size_t used;
            double v = stod(s, &used);
            if(used == s.size() && v > 0) return v;
        } catch(...){}
        cout << "  Please enter a number greater than 0.\n";
    }
}

// ---------- Diagram ----------

//Title: drawDiagram
//Purpose: draws the container side-on with the fill level marked
// shortcut: text drawing in the console, replace with QPainter once Qt is set up
void drawDiagram(const Container& c, double ml){
    const int rows = 20;
    // console characters are about twice as tall as wide, so double the width
    int width = (int)round(c.innerDiameterCM / c.heightCM * rows * 2);
    width = max(3, min(width, 50));

    double fill = fillHeight(c, ml);
    int filledRows = (int)round(min(fill, c.heightCM) / c.heightCM * rows);

    cout << "\n  " << c.name << " (" << c.innerDiameterCM << " cm wide, " << c.heightCM << " cm tall)\n";
    for(int r = rows; r >= 1; r--){
        cout << "  |" << string(width, r <= filledRows ? '~' : ' ') << "|";
        if(r == filledRows) cout << "  <- fills to " << round(fill * 10) / 10 << " cm";
        cout << '\n';
    }
    cout << "  +" << string(width, '-') << "+";
    if(filledRows == 0) cout << "  <- fills to " << round(fill * 10) / 10 << " cm";
    cout << '\n';
}

// ---------- Pages ----------

Ingredient chooseIngredient(){
    cout << "\nIngredient:\n";
    for(size_t i = 0; i < INGREDIENTS.size(); i++)
        cout << "  " << i + 1 << ") " << INGREDIENTS[i].name << '\n';
    cout << "  " << INGREDIENTS.size() + 1 << ") other (enter density)\n";
    while(true){
        string s = readLine("> ");
        try{
            int n = stoi(s);
            if(n >= 1 && n <= (int)INGREDIENTS.size()) return INGREDIENTS[n - 1];
            if(n == (int)INGREDIENTS.size() + 1){
                Ingredient other;
                other.name = readLine("Name: ");
                other.density = readPositive("Density in g/mL (water is 1): ");
                return other;
            }
        } catch(...){}
        cout << "  Pick a number from the list.\n";
    }
}

//Title: measurePage
//Purpose: asks for an amount, shows it in every unit, the fill height and the diagram
void measurePage(const Container& c){
    Ingredient ing = chooseIngredient();

    string unit;
    while(true){
        unit = toLower(readLine("Unit (g, ml, tsp, tbsp, cup): "));
        if(unit == "g" || mlPerUnit(unit) > 0) break;
        cout << "  Unknown unit.\n";
    }
    double amount = readPositive("Amount: ");

    double ml = (unit == "g") ? gramToMLIngredient(amount, ing.density) : convert(amount, unit, "ml");

    cout << fixed << setprecision(2);
    cout << "\n" << amount << ' ' << unit << " of " << ing.name << " is about:\n";
    cout << "  " << ml * ing.density << " g\n";
    for(string u : {"ml", "tsp", "tbsp", "cup"})
        cout << "  " << convert(ml, "ml", u) << ' ' << u << '\n';
    cout << defaultfloat << setprecision(6);

    drawDiagram(c, ml);

    // compare mL with mL (not mL with cm)
    double capacity = containerTotalVolML(c);
    if(ml > capacity)
        cout << "  Warning: that is more than the container holds (" << round(capacity) << " mL).\n";
    else
        cout << "  Uses " << round(ml / capacity * 100) << "% of the " << round(capacity) << " mL container.\n";
}

//Title: typeDimensionsPage
//Purpose: user types a new item's dimensions and can save it
Container typeDimensionsPage(){
    Container c;
    do{
        c.name = readLine("\nItem name: ");
        c.name.erase(remove(c.name.begin(), c.name.end(), '|'), c.name.end()); // '|' is the file separator
    } while(c.name.empty());
    c.innerDiameterCM = readPositive("Inner diameter (cm): ");
    c.heightCM = readPositive("Inner height (cm): ");

    if(toLower(readLine("Save this item for later? (y/n): ")) == "y"){
        if(saveItem(c)) cout << "  Saved.\n";
        else cout << "  Could not write " << ITEMS_FILE << ".\n";
    }
    return c;
}

//Title: pickItemPage (replaces itemExists)
//Purpose: lists saved items matching a name and lets the user pick one. Returns false if none picked.
bool pickItemPage(const string& filter, Container& picked){
    vector<Container> shown;
    for(const Container& c : loadItems())
        if(toLower(c.name).find(toLower(filter)) != string::npos) shown.push_back(c);

    if(shown.empty()){
        cout << "  No saved items" << (filter.empty() ? "" : " match \"" + filter + "\"") << ".\n";
        return false;
    }
    cout << '\n';
    for(size_t i = 0; i < shown.size(); i++)
        cout << "  " << i + 1 << ") " << shown[i].name << " - " << shown[i].innerDiameterCM
             << " x " << shown[i].heightCM << " cm, " << round(containerTotalVolML(shown[i])) << " mL\n";
    string s = readLine("Pick a number (or Enter to go back): ");
    try{
        int n = stoi(s);
        if(n >= 1 && n <= (int)shown.size()){
            picked = shown[n - 1];
            return true;
        }
    } catch(...){}
    return false;
}

//Title: photoPage
//Purpose: camera photo -> vision AI API -> JSON {name, height_cm, diameter_cm} -> user confirms
// shortcut: placeholder until Qt camera + a vision AI API key are set up
void photoPage(){
    cout << "  Photo lookup needs Qt (camera) and an AI API key. Not built yet - search or type the dimensions instead.\n";
}

//Title: mainPage
//Purpose: shows the main options: photo, search by name, type dimensions, history
void mainPage(){
    while(true){
        cout << "\n=== Fill Helper ===\n"
             << "1) Take a photo of the item\n"
             << "2) Search my items by name\n"
             << "3) Type the dimensions\n"
             << "4) History (all saved items)\n"
             << "0) Quit\n";
        string choice = readLine("> ");
        Container c;
        if(choice == "1") photoPage();
        else if(choice == "2"){
            if(pickItemPage(readLine("Name to search: "), c)) measurePage(c);
        }
        else if(choice == "3") measurePage(typeDimensionsPage());
        else if(choice == "4"){
            if(pickItemPage("", c)) measurePage(c);
        }
        else if(choice == "0") return;
        else cout << "  Pick 0-4.\n";
    }
}

int main(){
    runSelfChecks();
    mainPage();
    return 0;
}
