#pragma once

#include <optional>
#include <sqlite/sqlite3.h>

#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class value_t {
private:
    std::string value;

public:
    value_t() = default;

    value_t(std::string value) : value(std::move(value)) {}

    const std::string& as_string() const {
        return value;
    }

    int as_int() const {
        return std::stoi(value);
    }

    int64_t as_int64() const {
        return std::stoll(value);
    }

    double as_double() const {
        return std::stod(value);
    }

    bool empty() const {
        return value.empty();
    }

    operator const std::string&() const {
        return value;
    }
};

class row_t {
private:
    std::unordered_map<std::string, value_t> columns;

public:
    void insert(std::string key, std::string value) {
        columns.emplace(std::move(key), value_t(std::move(value)));
    }

    const value_t& operator[](std::string_view key) const {
        auto it = columns.find(std::string(key));

        if (it == columns.end())
            throw std::runtime_error("column not found");

        return it->second;
    }

    bool contains(std::string_view key) const {
        return columns.contains(std::string(key));
    }
};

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
    statement_t(statement_t&& other) noexcept : db(other.db), stmt(other.stmt) {
        other.db = nullptr;
        other.stmt = nullptr;
    }

    statement_t& operator=(statement_t&& other) noexcept {
        if (this != &other) {
            if (stmt)
                sqlite3_finalize(stmt);

            db = other.db;
            stmt = other.stmt;

            other.db = nullptr;
            other.stmt = nullptr;
        }

        return *this;
    }

    ~statement_t() {
        if (stmt) sqlite3_finalize(stmt);
    }

    statement_t& bind(std::string_view name, int value) {
        int index = sqlite3_bind_parameter_index(stmt, name.data());
        if (!index) throw std::runtime_error("invalid parameter name");
        int ret = sqlite3_bind_int(stmt, index, value);
        if (ret != SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(db));
        return *this;
    }

    statement_t& bind(std::string_view name, double value) {
        int index = sqlite3_bind_parameter_index(stmt, name.data());
        if (!index) throw std::runtime_error("invalid parameter name");
        int ret = sqlite3_bind_double(stmt, index, value);
        if (ret != SQLITE_OK)throw std::runtime_error(sqlite3_errmsg(db));
        return *this;
    }

    statement_t& bind(std::string_view name, int64_t value) {
        int index = sqlite3_bind_parameter_index(stmt, name.data());
        if (!index) throw std::runtime_error("invalid parameter name");
        int ret = sqlite3_bind_int64(stmt, index, value);
        if (ret != SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(db));
        return *this;
    }

    statement_t& bind(std::string_view name, std::string_view value) {
        int index = sqlite3_bind_parameter_index(stmt, name.data());
        if (!index) throw std::runtime_error("invalid parameter name");
        int ret = sqlite3_bind_text(stmt, index, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
        if (ret != SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(db));
        return *this;
    }

    statement_t& bind(std::string_view name, std::nullptr_t) {
        int index = sqlite3_bind_parameter_index(stmt, name.data());
        if (!index) throw std::runtime_error("invalid parameter name");
        int ret = sqlite3_bind_null(stmt, index);
        if (ret != SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(db));
        return *this;
    }

    void execute() {
        int ret = sqlite3_step(stmt);
        if (ret != SQLITE_DONE && ret != SQLITE_ROW) throw std::runtime_error(sqlite3_errmsg(db));
        reset();
    }

    std::vector<row_t> select_all() {
        std::vector<row_t> rows;

        while (true) {
            int ret = sqlite3_step(stmt);

            if (ret == SQLITE_DONE)
                break;

            if (ret != SQLITE_ROW)
                throw std::runtime_error(sqlite3_errmsg(db));

            int cols = sqlite3_column_count(stmt);

            row_t row;

            for (int i = 0; i < cols; i++) {
                const char* name = sqlite3_column_name(stmt, i);
                const unsigned char* text = sqlite3_column_text(stmt, i);

                row.insert(name ? name : "", text ? reinterpret_cast<const char*>(text): "");
            }

            rows.emplace_back(std::move(row));
        }

        reset();

        return rows;
    }

    std::optional<row_t> select_one() {
        int ret = sqlite3_step(stmt);

        if (ret == SQLITE_DONE) {
            reset();
            return std::nullopt;
        }

        if (ret != SQLITE_ROW)
            throw std::runtime_error(sqlite3_errmsg(db));

        int cols = sqlite3_column_count(stmt);

        row_t row;

        for (int i = 0; i < cols; i++) {
            const char* name = sqlite3_column_name(stmt, i);
            const unsigned char* text = sqlite3_column_text(stmt, i);

            row.insert(name ? name : "", text ? reinterpret_cast<const char*>(text) : "");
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

    database_t(database_t&& other) noexcept : db(other.db), path(std::move(other.path)) {
        other.db = nullptr;
    }

    database_t& operator=(database_t&& other) noexcept {
        if (this != &other) {
            if (db)
                sqlite3_close(db);

            db = other.db;
            path = std::move(other.path);

            other.db = nullptr;
        }

        return *this;
    }

    database_t(const database_t&) = delete;
    database_t& operator=(const database_t&) = delete;

    ~database_t() {
        if (db) sqlite3_close(db);
    }

    sqlite3* get_handle() noexcept {
        return db;
    }

    statement_t prepare(std::string_view sql) {
        return statement_t(db, sql);
    }
};