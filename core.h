// Shared logic for the console app (project.cpp) and the Qt app (gui.cpp).
#pragma once
#include <string>
#include <vector>

struct Container{
    std::string name;
    double innerDiameterCM;
    double heightCM;
};

struct Ingredient{
    std::string name;
    double density; // g/mL, approximate: powders vary by brand and how packed they are
};

extern const std::vector<Ingredient> INGREDIENTS;
extern const std::string ITEMS_FILE;

// Math (Phase 1)
double containerTotalVolML(const Container& c);
double fillHeight(const Container& c, double ml);
double gramToMLIngredient(double grams, double density);
double mlPerUnit(const std::string& unit);                              // 0 = unknown unit
double convert(double amount, const std::string& from, const std::string& to);

// Saved items (Phase 2)
std::vector<Container> loadItems();
bool saveItem(const Container& c);
bool deleteSavedItem(const Container& c);   // removes the first matching line from items.txt

// mL as you'd measure it in a kitchen, e.g. 6.25 -> "1¼ tsp", 473 -> "2 cups" (UTF-8)
std::string kitchenAmount(double ml);

std::string toLower(std::string s);
void runSelfChecks();
