#pragma once

#include <string>

#include <sqlite3.h>

namespace aerodata {

/** Minimal RAII wrapper around a SQLite connection. */
class Sqlite {
   public:
    explicit Sqlite(const std::string& path,
                    int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
    ~Sqlite();

    Sqlite(const Sqlite&) = delete;
    Sqlite& operator=(const Sqlite&) = delete;

    [[nodiscard]] sqlite3* handle() const { return db_; }
    void exec(const std::string& sql);
    void set_pragmas();

   private:
    sqlite3* db_ = nullptr;
};

/** RAII prepared statement with checked binds and steps. */
class Statement {
   public:
    Statement(const Sqlite& database, const std::string& sql);
    ~Statement();

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    void bind(int index, int value);
    void bind(int index, double value);
    void bind(int index, const std::string& value);
    void bind_null(int index);
    /** Returns true when a row is available, false when the statement is done. */
    bool step();
    void reset();

    [[nodiscard]] int column_int(int index) const;
    [[nodiscard]] double column_double(int index) const;
    [[nodiscard]] std::string column_text(int index) const;
    [[nodiscard]] bool column_is_null(int index) const;

   private:
    sqlite3* database_ = nullptr;
    sqlite3_stmt* statement_ = nullptr;
};

}  // namespace aerodata
