#pragma once

#include <string>
#include <vector>

// Une étape : une explication sur une position, et parfois un exercice à jouer.
struct CourseStep {
    const char* text;
    const char* fen = nullptr;       // nullptr : la position de départ
    const char* solution = nullptr;  // SAN ; le joueur joue un coup sur deux. « a|b » : plusieurs coups acceptés
    const char* success = nullptr;   // ce que l'exercice a montré
    const char* arrows = "";         // « e2e4 g1f3 »
    const char* squares = "";        // « d4 e4 »
    // Une pièce blanche seule sur le plateau, puis les souris à attraper : « Ra1 d4 d7 ».
    const char* hunt = nullptr;
};

struct Course {
    const char* key;  // dans la progression enregistrée
    const char* name;
    const char* level;
    const char* summary;
    std::vector<CourseStep> steps;
};

struct CourseGroup {
    const char* name;
    std::vector<Course> courses;
};

const std::vector<CourseGroup>& courseGroups();  // le premier : une leçon par pièce
const Course* courseNamed(const std::string& key);  // nullptr : elle n'existe plus
