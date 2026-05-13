#pragma once

#include <sqlite/sqlite3.h>

#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

class statement_t {
private:
    sqlite3* db = nullptr;
    sqlite3_stmt* stmt = nullptr;

    void reset() {
        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
    }

public:
    statement_t(sqlite3* db_, std::string_view sql) : db(db_) {
        if (sqlite3_prepare_v2(
                db,
                sql.data(),
                static_cast<int>(sql.size()),
                &stmt,
                nullptr
            ) != SQLITE_OK)
        {
            throw std::runtime_error(sqlite3_errmsg(db));
        }
    }

    statement_t(const statement_t&) = delete;
    statement_t& operator=(const statement_t&) = delete;

    ~statement_t() {
        if (stmt) sqlite3_finalize(stmt);
    }

    statement_t& bind(std::string_view name, int value) {
        int index = sqlite3_bind_parameter_index(stmt, name.data());
        if (!index) throw std::runtime_error("invalid parameter name");
        sqlite3_bind_int(stmt, index, value);
        return *this;
    }

    statement_t& bind(std::string_view name, double value) {
        int index = sqlite3_bind_parameter_index(stmt, name.data());
        if (!index) throw std::runtime_error("invalid parameter name");
        sqlite3_bind_double(stmt, index, value);
        return *this;
    }

    statement_t& bind(std::string_view name, std::string_view value) {
        int index = sqlite3_bind_parameter_index(stmt, name.data());
        if (!index) throw std::runtime_error("invalid parameter name");

        sqlite3_bind_text(
            stmt,
            index,
            value.data(),
            static_cast<int>(value.size()),
            SQLITE_TRANSIENT
        );

        return *this;
    }

    void execute() {
        int ret = sqlite3_step(stmt);
        if (ret != SQLITE_DONE && ret != SQLITE_ROW)
            throw std::runtime_error(sqlite3_errmsg(db));
        reset();
    }

    std::vector<std::vector<std::string>> select_all() {
        std::vector<std::vector<std::string>> rows;

        while (true) {
            int ret = sqlite3_step(stmt);

            if (ret == SQLITE_DONE)
                break;
            
            if (ret != SQLITE_ROW)
                throw std::runtime_error(sqlite3_errmsg(db));

            int cols = sqlite3_column_count(stmt);
            std::vector<std::string> row;
            row.reserve(cols);

            for (int i = 0; i < cols; i++) {
                const unsigned char* text = sqlite3_column_text(stmt, i);
                row.emplace_back(text ? reinterpret_cast<const char*>(text) : "");
            }

            rows.emplace_back(std::move(row));
        }

        reset();
        return rows;
    }

    std::vector<std::string> select_one() {
        int ret = sqlite3_step(stmt);

        if (ret == SQLITE_DONE) {
            reset();
            return {};
        }

        if (ret != SQLITE_ROW)
            throw std::runtime_error(sqlite3_errmsg(db));

        int cols = sqlite3_column_count(stmt);
        std::vector<std::string> row;
        row.reserve(cols);

        for (int i = 0; i < cols; i++) {
            const unsigned char* text = sqlite3_column_text(stmt, i);
            row.emplace_back(text ? reinterpret_cast<const char*>(text) : "");
        }

        reset();
        return row;
    }
};

class database_t {
private:
    sqlite3* db = nullptr;
    std::string path;

public:
    database_t() = delete;

    explicit database_t(std::string_view db_path,
        int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE)
        : path(db_path)
    {
        if (sqlite3_open_v2(path.c_str(), &db, flags, nullptr) != SQLITE_OK) {
            std::string err = sqlite3_errmsg(db);
            sqlite3_close(db);
            db = nullptr;
            throw std::runtime_error(err);
        }
    }

    ~database_t() {
        if (db) sqlite3_close(db);
    }

    database_t(const database_t&) = delete;
    database_t& operator=(const database_t&) = delete;

    sqlite3* get_handle() noexcept {
        return db;
    }

    statement_t prepare(std::string_view sql) {
        return statement_t(db, sql);
    }
};