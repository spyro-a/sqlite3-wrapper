#include <iostream>

#include "database.hpp"

int main() {
    database_t db("asset/chinook.sqlite");

    auto rows = db.prepare(
        "SELECT * FROM Artist WHERE Name LIKE :name"
    )
    .bind(":name", "a%")
    .select_all();

    for (auto& row : rows) {
        for (auto& col : row) {
            std::cout << col << " ";
        }

        std::cout << "\n";
    }
}