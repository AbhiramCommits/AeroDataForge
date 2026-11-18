#include "aerodata/sqlite.hpp"

#include <stdexcept>

namespace aerodata {
namespace {

[[noreturn]] void throw_sqlite(sqlite3* database, const std::string& context, int code) {
    const char* message = database != nullptr ? sqlite3_errmsg(database) : sqlite3_errstr(code);
    throw std::runtime_error(context + ": " + (message != nullptr ? message : "unknown error"));
}

}  // namespace

Sqlite::Sqlite(const std::string& path, int flags) {
    const int code = sqlite3_open_v2(path.c_str(), &db_, flags, nullptr);
    if (code != SQLITE_OK) {
        const std::string message = db_ != nullptr ? sqlite3_errmsg(db_) : "cannot open";
        sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error("cannot open SQLite database '" + path + "': " + message);
    }
}

Sqlite::~Sqlite() {
    if (db_ != nullptr) {
        sqlite3_close(db_);
    }
}

void Sqlite::exec(const std::string& sql) {
    char* message = nullptr;
    const int code = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &message);
    if (code != SQLITE_OK) {
        const std::string detail = message != nullptr ? message : sqlite3_errmsg(db_);
        sqlite3_free(message);
        throw std::runtime_error("SQLite exec failed: " + detail);
    }
}

void Sqlite::set_pragmas() {
    exec("PRAGMA journal_mode=DELETE;");
    exec("PRAGMA synchronous=FULL;");
    exec("PRAGMA foreign_keys=ON;");
}

Statement::Statement(const Sqlite& database, const std::string& sql)
    : database_(database.handle()) {
    const int code = sqlite3_prepare_v2(database_, sql.c_str(), -1, &statement_, nullptr);
    if (code != SQLITE_OK) {
        throw_sqlite(database_, "cannot prepare statement", code);
    }
}

Statement::~Statement() {
    if (statement_ != nullptr) {
        sqlite3_finalize(statement_);
    }
}

void Statement::bind(int index, int value) {
    const int code = sqlite3_bind_int(statement_, index, value);
    if (code != SQLITE_OK) {
        throw_sqlite(database_, "bind int failed", code);
    }
}

void Statement::bind(int index, double value) {
    const int code = sqlite3_bind_double(statement_, index, value);
    if (code != SQLITE_OK) {
        throw_sqlite(database_, "bind double failed", code);
    }
}

void Statement::bind(int index, const std::string& value) {
    const int code = sqlite3_bind_text(statement_, index, value.c_str(),
                                       static_cast<int>(value.size()), SQLITE_TRANSIENT);
    if (code != SQLITE_OK) {
        throw_sqlite(database_, "bind text failed", code);
    }
}

void Statement::bind_null(int index) {
    const int code = sqlite3_bind_null(statement_, index);
    if (code != SQLITE_OK) {
        throw_sqlite(database_, "bind null failed", code);
    }
}

bool Statement::step() {
    const int code = sqlite3_step(statement_);
    if (code == SQLITE_ROW) {
        return true;
    }
    if (code == SQLITE_DONE) {
        return false;
    }
    throw_sqlite(database_, "statement step failed", code);
}

void Statement::reset() {
    sqlite3_reset(statement_);
    sqlite3_clear_bindings(statement_);
}

int Statement::column_int(int index) const {
    return sqlite3_column_int(statement_, index);
}

double Statement::column_double(int index) const {
    return sqlite3_column_double(statement_, index);
}

std::string Statement::column_text(int index) const {
    const unsigned char* text = sqlite3_column_text(statement_, index);
    if (text == nullptr) {
        return {};
    }
    return std::string(reinterpret_cast<const char*>(text));
}

bool Statement::column_is_null(int index) const {
    return sqlite3_column_type(statement_, index) == SQLITE_NULL;
}

}  // namespace aerodata
