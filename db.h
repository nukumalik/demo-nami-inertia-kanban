#ifndef NAMI_KANBAN_DB_H
#define NAMI_KANBAN_DB_H

#include <errno.h>
#include <sqlite3.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static sqlite3* nami_kb_db = NULL;

static inline int nami_kb_mkdir_p(const char* path) {
    if (!path || path[0] == '\0') return -1;
    char tmp[1024];
    size_t len = strlen(path);
    if (len >= sizeof(tmp)) return -1;
    memcpy(tmp, path, len + 1);
    if (len > 1 && tmp[len - 1] == '/') tmp[len - 1] = '\0';
    for (char* p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

static inline void nami_kb_raw_append(char** buf, size_t* len, size_t* cap, const char* s) {
    if (!s) return;
    size_t slen = strlen(s);
    if (*len + slen + 1 > *cap) {
        size_t ncap = (*cap == 0) ? 256 : *cap;
        while (ncap < *len + slen + 1) ncap *= 2;
        char* nb = (char*)realloc(*buf, ncap);
        if (!nb) return;
        *buf = nb;
        *cap = ncap;
    }
    memcpy(*buf + *len, s, slen);
    *len += slen;
    (*buf)[*len] = '\0';
}

static inline void nami_kb_json_str_append(char** buf, size_t* len, size_t* cap, const char* s) {
    if (!s) {
        nami_kb_raw_append(buf, len, cap, "null");
        return;
    }
    nami_kb_raw_append(buf, len, cap, "\"");
    size_t slen = strlen(s);
    size_t need = *len + slen * 6 + 16;
    if (need > *cap) {
        size_t ncap = (*cap == 0) ? 256 : *cap;
        while (ncap < need) ncap *= 2;
        char* nb = (char*)realloc(*buf, ncap);
        if (!nb) return;
        *buf = nb;
        *cap = ncap;
    }
    for (size_t i = 0; i < slen; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"') { (*buf)[(*len)++] = '\\'; (*buf)[(*len)++] = '"'; }
        else if (c == '\\') { (*buf)[(*len)++] = '\\'; (*buf)[(*len)++] = '\\'; }
        else if (c == '\b') { (*buf)[(*len)++] = '\\'; (*buf)[(*len)++] = 'b'; }
        else if (c == '\f') { (*buf)[(*len)++] = '\\'; (*buf)[(*len)++] = 'f'; }
        else if (c == '\n') { (*buf)[(*len)++] = '\\'; (*buf)[(*len)++] = 'n'; }
        else if (c == '\r') { (*buf)[(*len)++] = '\\'; (*buf)[(*len)++] = 'r'; }
        else if (c == '\t') { (*buf)[(*len)++] = '\\'; (*buf)[(*len)++] = 't'; }
        else if (c < 0x20) {
            char esc[8];
            snprintf(esc, sizeof(esc), "\\u%04x", (unsigned int)c);
            memcpy(*buf + *len, esc, 6);
            *len += 6;
        } else {
            (*buf)[(*len)++] = (char)c;
        }
    }
    (*buf)[(*len)++] = '"';
    (*buf)[*len] = '\0';
}

static inline char* nami_kb_last_buf(void) {
    static char* buf = NULL;
    return buf;
}

static inline int nami_db_open(const char* path) {
    if (nami_kb_db) return 0;
    if (sqlite3_open(path, &nami_kb_db) != SQLITE_OK) {
        if (nami_kb_db) { sqlite3_close(nami_kb_db); nami_kb_db = NULL; }
        return -1;
    }
    const char* ddl =
        "PRAGMA foreign_keys = ON;"
        "PRAGMA journal_mode = WAL;"
        "CREATE TABLE IF NOT EXISTS users ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  email TEXT NOT NULL UNIQUE,"
        "  name TEXT NOT NULL,"
        "  password_hash TEXT NOT NULL,"
        "  created_at INTEGER NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS issues ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
        "  title TEXT NOT NULL,"
        "  description TEXT NOT NULL DEFAULT '',"
        "  status TEXT NOT NULL CHECK(status IN ('todo', 'doing', 'done')) DEFAULT 'todo',"
        "  priority TEXT NOT NULL CHECK(priority IN ('low', 'medium', 'high')) DEFAULT 'medium',"
        "  position INTEGER NOT NULL DEFAULT 0,"
        "  attachment_name TEXT,"
        "  attachment_path TEXT,"
        "  created_at INTEGER NOT NULL,"
        "  updated_at INTEGER NOT NULL"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_issues_user_status ON issues(user_id, status, position);";
    char* err = NULL;
    int rc = sqlite3_exec(nami_kb_db, ddl, NULL, NULL, &err);
    if (err) sqlite3_free(err);
    return (rc == SQLITE_OK) ? 0 : -1;
}

static inline void nami_db_close(void) {
    if (nami_kb_db) {
        sqlite3_close(nami_kb_db);
        nami_kb_db = NULL;
    }
}

static inline int64_t nami_db_user_count(void) {
    if (!nami_kb_db) return 0;
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(nami_kb_db, "SELECT COUNT(*) FROM users;", -1, &stmt, NULL) != SQLITE_OK) {
        return 0;
    }
    int64_t count = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        count = (int64_t)sqlite3_column_int64(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return count;
}

static inline int64_t nami_db_create_user(const char* email, const char* name, const char* password_hash, int64_t now_ms) {
    if (!nami_kb_db) return -1;
    sqlite3_stmt* stmt = NULL;
    const char* sql = "INSERT INTO users (email, name, password_hash, created_at) VALUES (?, ?, ?, ?);";
    if (sqlite3_prepare_v2(nami_kb_db, sql, -1, &stmt, NULL) != SQLITE_OK) return -1;
    sqlite3_bind_text(stmt, 1, email ? email : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, name ? name : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, password_hash ? password_hash : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, now_ms);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return -1;
    return (int64_t)sqlite3_last_insert_rowid(nami_kb_db);
}

static inline const char* nami_db_find_user_by_email_json(const char* email) {
    static char* last_buf = NULL;
    free(last_buf);
    last_buf = NULL;
    if (!nami_kb_db || !email) return "";
    sqlite3_stmt* stmt = NULL;
    const char* sql = "SELECT id, name, email, password_hash FROM users WHERE email = ? LIMIT 1;";
    if (sqlite3_prepare_v2(nami_kb_db, sql, -1, &stmt, NULL) != SQLITE_OK) return "";
    sqlite3_bind_text(stmt, 1, email, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return "";
    }
    int64_t id = (int64_t)sqlite3_column_int64(stmt, 0);
    const char* name = (const char*)sqlite3_column_text(stmt, 1);
    const char* em = (const char*)sqlite3_column_text(stmt, 2);
    const char* ph = (const char*)sqlite3_column_text(stmt, 3);
    size_t len = 0, cap = 0;
    char head[64];
    snprintf(head, sizeof(head), "{\"id\":%lld,\"name\":", (long long)id);
    nami_kb_raw_append(&last_buf, &len, &cap, head);
    nami_kb_json_str_append(&last_buf, &len, &cap, name ? name : "");
    nami_kb_raw_append(&last_buf, &len, &cap, ",\"email\":");
    nami_kb_json_str_append(&last_buf, &len, &cap, em ? em : "");
    nami_kb_raw_append(&last_buf, &len, &cap, ",\"password_hash\":");
    nami_kb_json_str_append(&last_buf, &len, &cap, ph ? ph : "");
    nami_kb_raw_append(&last_buf, &len, &cap, "}");
    sqlite3_finalize(stmt);
    return last_buf ? last_buf : "";
}

static inline const char* nami_db_find_user_by_id_json(int64_t user_id) {
    static char* last_buf = NULL;
    free(last_buf);
    last_buf = NULL;
    if (!nami_kb_db || user_id <= 0) return "";
    sqlite3_stmt* stmt = NULL;
    const char* sql = "SELECT id, name, email FROM users WHERE id = ? LIMIT 1;";
    if (sqlite3_prepare_v2(nami_kb_db, sql, -1, &stmt, NULL) != SQLITE_OK) return "";
    sqlite3_bind_int64(stmt, 1, user_id);
    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return "";
    }
    int64_t id = (int64_t)sqlite3_column_int64(stmt, 0);
    const char* name = (const char*)sqlite3_column_text(stmt, 1);
    const char* em = (const char*)sqlite3_column_text(stmt, 2);
    size_t len = 0, cap = 0;
    char head[64];
    snprintf(head, sizeof(head), "{\"id\":%lld,\"name\":", (long long)id);
    nami_kb_raw_append(&last_buf, &len, &cap, head);
    nami_kb_json_str_append(&last_buf, &len, &cap, name ? name : "");
    nami_kb_raw_append(&last_buf, &len, &cap, ",\"email\":");
    nami_kb_json_str_append(&last_buf, &len, &cap, em ? em : "");
    nami_kb_raw_append(&last_buf, &len, &cap, "}");
    sqlite3_finalize(stmt);
    return last_buf ? last_buf : "";
}

static inline int64_t nami_db_next_position(int64_t user_id, const char* status) {
    if (!nami_kb_db) return 0;
    sqlite3_stmt* stmt = NULL;
    const char* sql = "SELECT COALESCE(MAX(position) + 1, 0) FROM issues WHERE user_id = ? AND status = ?;";
    if (sqlite3_prepare_v2(nami_kb_db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int64(stmt, 1, user_id);
    sqlite3_bind_text(stmt, 2, status ? status : "todo", -1, SQLITE_TRANSIENT);
    int64_t next_pos = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        next_pos = (int64_t)sqlite3_column_int64(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return next_pos;
}

static inline int64_t nami_db_create_issue(
    int64_t user_id,
    const char* title,
    const char* description,
    const char* status,
    const char* priority,
    const char* attachment_name,
    const char* attachment_path,
    int64_t now_ms
) {
    if (!nami_kb_db) return -1;
    const char* st = (status && status[0]) ? status : "todo";
    const char* pr = (priority && priority[0]) ? priority : "medium";
    int64_t pos = nami_db_next_position(user_id, st);
    sqlite3_stmt* stmt = NULL;
    const char* sql =
        "INSERT INTO issues (user_id, title, description, status, priority, position, attachment_name, attachment_path, created_at, updated_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    if (sqlite3_prepare_v2(nami_kb_db, sql, -1, &stmt, NULL) != SQLITE_OK) return -1;
    sqlite3_bind_int64(stmt, 1, user_id);
    sqlite3_bind_text(stmt, 2, title ? title : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, description ? description : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, st, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, pr, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 6, pos);
    if (attachment_name && attachment_name[0] != '\0') {
        sqlite3_bind_text(stmt, 7, attachment_name, -1, SQLITE_TRANSIENT);
    } else {
        sqlite3_bind_null(stmt, 7);
    }
    if (attachment_path && attachment_path[0] != '\0') {
        sqlite3_bind_text(stmt, 8, attachment_path, -1, SQLITE_TRANSIENT);
    } else {
        sqlite3_bind_null(stmt, 8);
    }
    sqlite3_bind_int64(stmt, 9, now_ms);
    sqlite3_bind_int64(stmt, 10, now_ms);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return -1;
    return (int64_t)sqlite3_last_insert_rowid(nami_kb_db);
}

static inline const char* nami_db_list_issues_json(int64_t user_id, const char* status_filter, const char* q_filter) {
    static char* last_buf = NULL;
    free(last_buf);
    last_buf = NULL;
    if (!nami_kb_db) return "[]";

    int has_status = (status_filter && status_filter[0] != '\0');
    int has_q = (q_filter && q_filter[0] != '\0');
    const char* sql =
        "SELECT id, user_id, title, description, status, priority, position, attachment_name, attachment_path, created_at, updated_at "
        "FROM issues WHERE user_id = ? "
        "AND (? = 0 OR status = ?) "
        "AND (? = 0 OR lower(title) LIKE lower(?) OR lower(description) LIKE lower(?)) "
        "ORDER BY CASE status WHEN 'todo' THEN 0 WHEN 'doing' THEN 1 ELSE 2 END, position ASC, id ASC;";

    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(nami_kb_db, sql, -1, &stmt, NULL) != SQLITE_OK) return "[]";
    sqlite3_bind_int64(stmt, 1, user_id);
    sqlite3_bind_int(stmt, 2, has_status ? 1 : 0);
    sqlite3_bind_text(stmt, 3, has_status ? status_filter : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, has_q ? 1 : 0);

    size_t qlen = has_q ? strlen(q_filter) : 0;
    char* pattern = (char*)malloc(qlen + 3);
    if (pattern) {
        if (has_q) {
            snprintf(pattern, qlen + 3, "%%%s%%", q_filter);
        } else {
            pattern[0] = '\0';
        }
    }
    sqlite3_bind_text(stmt, 5, pattern ? pattern : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, pattern ? pattern : "", -1, SQLITE_TRANSIENT);
    free(pattern);

    size_t len = 0, cap = 0;
    nami_kb_raw_append(&last_buf, &len, &cap, "[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (!first) nami_kb_raw_append(&last_buf, &len, &cap, ",");
        first = 0;
        int64_t id = (int64_t)sqlite3_column_int64(stmt, 0);
        int64_t uid = (int64_t)sqlite3_column_int64(stmt, 1);
        const char* title = (const char*)sqlite3_column_text(stmt, 2);
        const char* desc = (const char*)sqlite3_column_text(stmt, 3);
        const char* st = (const char*)sqlite3_column_text(stmt, 4);
        const char* pr = (const char*)sqlite3_column_text(stmt, 5);
        int64_t pos = (int64_t)sqlite3_column_int64(stmt, 6);
        const char* aname = (const char*)sqlite3_column_text(stmt, 7);
        const char* apath = (const char*)sqlite3_column_text(stmt, 8);
        int64_t created_at = (int64_t)sqlite3_column_int64(stmt, 9);
        int64_t updated_at = (int64_t)sqlite3_column_int64(stmt, 10);

        char head[96];
        snprintf(head, sizeof(head), "{\"id\":%lld,\"user_id\":%lld,\"title\":", (long long)id, (long long)uid);
        nami_kb_raw_append(&last_buf, &len, &cap, head);
        nami_kb_json_str_append(&last_buf, &len, &cap, title ? title : "");
        nami_kb_raw_append(&last_buf, &len, &cap, ",\"description\":");
        nami_kb_json_str_append(&last_buf, &len, &cap, desc ? desc : "");
        nami_kb_raw_append(&last_buf, &len, &cap, ",\"status\":");
        nami_kb_json_str_append(&last_buf, &len, &cap, st ? st : "todo");
        nami_kb_raw_append(&last_buf, &len, &cap, ",\"priority\":");
        nami_kb_json_str_append(&last_buf, &len, &cap, pr ? pr : "medium");
        char mid[64];
        snprintf(mid, sizeof(mid), ",\"position\":%lld,\"attachment_name\":", (long long)pos);
        nami_kb_raw_append(&last_buf, &len, &cap, mid);
        nami_kb_json_str_append(&last_buf, &len, &cap, aname);
        nami_kb_raw_append(&last_buf, &len, &cap, ",\"attachment_path\":");
        nami_kb_json_str_append(&last_buf, &len, &cap, apath);
        char tail[96];
        snprintf(tail, sizeof(tail), ",\"created_at\":%lld,\"updated_at\":%lld}", (long long)created_at, (long long)updated_at);
        nami_kb_raw_append(&last_buf, &len, &cap, tail);
    }
    sqlite3_finalize(stmt);
    nami_kb_raw_append(&last_buf, &len, &cap, "]");
    return last_buf ? last_buf : "[]";
}

static inline const char* nami_db_counts_json(int64_t user_id) {
    static char buf[160];
    int64_t todo = 0, doing = 0, done = 0;
    if (nami_kb_db) {
        sqlite3_stmt* stmt = NULL;
        const char* sql = "SELECT status, COUNT(*) FROM issues WHERE user_id = ? GROUP BY status;";
        if (sqlite3_prepare_v2(nami_kb_db, sql, -1, &stmt, NULL) == SQLITE_OK) {
            sqlite3_bind_int64(stmt, 1, user_id);
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                const char* st = (const char*)sqlite3_column_text(stmt, 0);
                int64_t c = (int64_t)sqlite3_column_int64(stmt, 1);
                if (st && strcmp(st, "todo") == 0) todo = c;
                else if (st && strcmp(st, "doing") == 0) doing = c;
                else if (st && strcmp(st, "done") == 0) done = c;
            }
            sqlite3_finalize(stmt);
        }
    }
    int64_t total = todo + doing + done;
    snprintf(
        buf,
        sizeof(buf),
        "{\"todo\":%lld,\"doing\":%lld,\"done\":%lld,\"total\":%lld}",
        (long long)todo,
        (long long)doing,
        (long long)done,
        (long long)total
    );
    return buf;
}

static inline int nami_kb_reindex_column(int64_t user_id, const char* status, int64_t insert_id, int64_t insert_pos) {
    sqlite3_stmt* stmt = NULL;
    const char* sel =
        "SELECT id FROM issues WHERE user_id = ? AND status = ? AND id != ? ORDER BY position ASC, id ASC;";
    if (sqlite3_prepare_v2(nami_kb_db, sel, -1, &stmt, NULL) != SQLITE_OK) return -1;
    sqlite3_bind_int64(stmt, 1, user_id);
    sqlite3_bind_text(stmt, 2, status, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, insert_id);

    int64_t* ids = NULL;
    size_t count = 0, cap = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (count == cap) {
            size_t ncap = (cap == 0) ? 16 : cap * 2;
            int64_t* nids = (int64_t*)realloc(ids, ncap * sizeof(int64_t));
            if (!nids) {
                free(ids);
                sqlite3_finalize(stmt);
                return -1;
            }
            ids = nids;
            cap = ncap;
        }
        ids[count++] = (int64_t)sqlite3_column_int64(stmt, 0);
    }
    sqlite3_finalize(stmt);

    sqlite3_stmt* upd = NULL;
    if (sqlite3_prepare_v2(nami_kb_db, "UPDATE issues SET position = ? WHERE id = ? AND user_id = ?;", -1, &upd, NULL) != SQLITE_OK) {
        free(ids);
        return -1;
    }

    int64_t target_idx = insert_pos;
    if (insert_id > 0) {
        if (target_idx < 0) target_idx = 0;
        if (target_idx > (int64_t)count) target_idx = (int64_t)count;
    }

    int64_t pos = 0;
    int inserted = (insert_id <= 0);
    for (size_t i = 0; i < count; i++) {
        if (!inserted && pos == target_idx) {
            sqlite3_reset(upd);
            sqlite3_bind_int64(upd, 1, pos++);
            sqlite3_bind_int64(upd, 2, insert_id);
            sqlite3_bind_int64(upd, 3, user_id);
            if (sqlite3_step(upd) != SQLITE_DONE) { sqlite3_finalize(upd); free(ids); return -1; }
            inserted = 1;
        }
        sqlite3_reset(upd);
        sqlite3_bind_int64(upd, 1, pos++);
        sqlite3_bind_int64(upd, 2, ids[i]);
        sqlite3_bind_int64(upd, 3, user_id);
        if (sqlite3_step(upd) != SQLITE_DONE) { sqlite3_finalize(upd); free(ids); return -1; }
    }
    if (!inserted) {
        sqlite3_reset(upd);
        sqlite3_bind_int64(upd, 1, pos++);
        sqlite3_bind_int64(upd, 2, insert_id);
        sqlite3_bind_int64(upd, 3, user_id);
        if (sqlite3_step(upd) != SQLITE_DONE) { sqlite3_finalize(upd); free(ids); return -1; }
    }

    sqlite3_finalize(upd);
    free(ids);
    return 0;
}

static inline int nami_db_update_and_reorder_issue(
    int64_t issue_id,
    int64_t user_id,
    int has_title,
    const char* title,
    int has_description,
    const char* description,
    int has_priority,
    const char* priority,
    int has_status,
    const char* new_status,
    int has_position,
    int64_t new_position,
    int64_t now_ms
) {
    if (!nami_kb_db || issue_id <= 0 || user_id <= 0) return -1;
    if (sqlite3_exec(nami_kb_db, "BEGIN IMMEDIATE;", NULL, NULL, NULL) != SQLITE_OK) return -1;

    sqlite3_stmt* sel = NULL;
    if (sqlite3_prepare_v2(nami_kb_db, "SELECT status, position FROM issues WHERE id = ? AND user_id = ? LIMIT 1;", -1, &sel, NULL) != SQLITE_OK) {
        sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
        return -1;
    }
    sqlite3_bind_int64(sel, 1, issue_id);
    sqlite3_bind_int64(sel, 2, user_id);
    if (sqlite3_step(sel) != SQLITE_ROW) {
        sqlite3_finalize(sel);
        sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
        return 0; // not found
    }
    const char* old_st_raw = (const char*)sqlite3_column_text(sel, 0);
    char old_status[16];
    snprintf(old_status, sizeof(old_status), "%s", old_st_raw ? old_st_raw : "todo");
    int64_t old_pos = (int64_t)sqlite3_column_int64(sel, 1);
    sqlite3_finalize(sel);

    const char* target_status = (has_status && new_status && new_status[0]) ? new_status : old_status;
    int64_t target_pos = has_position ? new_position : (strcmp(target_status, old_status) == 0 ? old_pos : 999999);

    sqlite3_stmt* upd = NULL;
    const char* upd_sql =
        "UPDATE issues SET "
        "title = CASE WHEN ? = 1 THEN ? ELSE title END, "
        "description = CASE WHEN ? = 1 THEN ? ELSE description END, "
        "priority = CASE WHEN ? = 1 THEN ? ELSE priority END, "
        "status = ?, "
        "updated_at = ? "
        "WHERE id = ? AND user_id = ?;";
    if (sqlite3_prepare_v2(nami_kb_db, upd_sql, -1, &upd, NULL) != SQLITE_OK) {
        sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
        return -1;
    }
    sqlite3_bind_int(upd, 1, has_title ? 1 : 0);
    sqlite3_bind_text(upd, 2, title ? title : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(upd, 3, has_description ? 1 : 0);
    sqlite3_bind_text(upd, 4, description ? description : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(upd, 5, has_priority ? 1 : 0);
    sqlite3_bind_text(upd, 6, priority ? priority : "medium", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(upd, 7, target_status, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(upd, 8, now_ms);
    sqlite3_bind_int64(upd, 9, issue_id);
    sqlite3_bind_int64(upd, 10, user_id);
    int rc = sqlite3_step(upd);
    sqlite3_finalize(upd);
    if (rc != SQLITE_DONE) {
        sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
        return -1;
    }

    if (has_status || has_position) {
        if (strcmp(old_status, target_status) != 0) {
            if (nami_kb_reindex_column(user_id, old_status, 0, 0) != 0) {
                sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
                return -1;
            }
        }
        if (nami_kb_reindex_column(user_id, target_status, issue_id, target_pos) != 0) {
            sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
            return -1;
        }
    }

    if (sqlite3_exec(nami_kb_db, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
        return -1;
    }
    return 1;
}

static inline const char* nami_db_get_issue_attachment(int64_t issue_id, int64_t user_id) {
    static char buf[256];
    buf[0] = '\0';
    if (!nami_kb_db || issue_id <= 0 || user_id <= 0) return "";
    sqlite3_stmt* stmt = NULL;
    const char* sql = "SELECT attachment_path FROM issues WHERE id = ? AND user_id = ? LIMIT 1;";
    if (sqlite3_prepare_v2(nami_kb_db, sql, -1, &stmt, NULL) != SQLITE_OK) return "";
    sqlite3_bind_int64(stmt, 1, issue_id);
    sqlite3_bind_int64(stmt, 2, user_id);
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const char* p = (const char*)sqlite3_column_text(stmt, 0);
        if (p) snprintf(buf, sizeof(buf), "%s", p);
    }
    sqlite3_finalize(stmt);
    return buf;
}

static inline int nami_db_attachment_owned_by(const char* attachment_path, int64_t user_id) {
    if (!nami_kb_db || !attachment_path || attachment_path[0] == '\0' || user_id <= 0) return 0;
    sqlite3_stmt* stmt = NULL;
    const char* sql = "SELECT 1 FROM issues WHERE attachment_path = ? AND user_id = ? LIMIT 1;";
    if (sqlite3_prepare_v2(nami_kb_db, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_text(stmt, 1, attachment_path, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, user_id);
    int owned = (sqlite3_step(stmt) == SQLITE_ROW) ? 1 : 0;
    sqlite3_finalize(stmt);
    return owned;
}

static inline int nami_db_delete_issue(int64_t issue_id, int64_t user_id) {
    if (!nami_kb_db || issue_id <= 0 || user_id <= 0) return -1;
    if (sqlite3_exec(nami_kb_db, "BEGIN IMMEDIATE;", NULL, NULL, NULL) != SQLITE_OK) return -1;

    sqlite3_stmt* sel = NULL;
    char old_status[16];
    old_status[0] = '\0';
    if (sqlite3_prepare_v2(nami_kb_db, "SELECT status FROM issues WHERE id = ? AND user_id = ? LIMIT 1;", -1, &sel, NULL) != SQLITE_OK) {
        sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
        return -1;
    }
    sqlite3_bind_int64(sel, 1, issue_id);
    sqlite3_bind_int64(sel, 2, user_id);
    if (sqlite3_step(sel) != SQLITE_ROW) {
        sqlite3_finalize(sel);
        sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
        return 0;
    }
    const char* st = (const char*)sqlite3_column_text(sel, 0);
    if (st) snprintf(old_status, sizeof(old_status), "%s", st);
    sqlite3_finalize(sel);

    sqlite3_stmt* del = NULL;
    if (sqlite3_prepare_v2(nami_kb_db, "DELETE FROM issues WHERE id = ? AND user_id = ?;", -1, &del, NULL) != SQLITE_OK) {
        sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
        return -1;
    }
    sqlite3_bind_int64(del, 1, issue_id);
    sqlite3_bind_int64(del, 2, user_id);
    int rc = sqlite3_step(del);
    int changes = sqlite3_changes(nami_kb_db);
    sqlite3_finalize(del);
    if (rc != SQLITE_DONE) {
        sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
        return -1;
    }
    if (changes > 0 && old_status[0] != '\0') {
        if (nami_kb_reindex_column(user_id, old_status, 0, 0) != 0) {
            sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
            return -1;
        }
    }
    if (sqlite3_exec(nami_kb_db, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        sqlite3_exec(nami_kb_db, "ROLLBACK;", NULL, NULL, NULL);
        return -1;
    }
    return changes;
}

static unsigned char* nami_fs_bin_buf = NULL;
static size_t nami_fs_bin_len = 0;
static size_t nami_fs_bin_cap = 0;

#define NAMI_ASSET_CACHE_MAX 16
#define NAMI_ASSET_CACHE_MAX_TOTAL (4 * 1024 * 1024)
typedef struct {
    char* path;
    char* content;
    size_t len;
} nami_asset_cache_entry_t;
static nami_asset_cache_entry_t nami_asset_cache[NAMI_ASSET_CACHE_MAX];
static size_t nami_asset_cache_count = 0;
static size_t nami_asset_cache_total = 0;

static inline const char* nami_fs_read_file_text(const char* path) {
    if (!path || path[0] == '\0') return "";
    for (size_t i = 0; i < nami_asset_cache_count; i++) {
        if (nami_asset_cache[i].path && strcmp(nami_asset_cache[i].path, path) == 0) {
            return nami_asset_cache[i].content;
        }
    }
    FILE* f = fopen(path, "rb");
    if (!f) return "";
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return ""; }
    long sz = ftell(f);
    if (sz < 0 || sz > 8 * 1024 * 1024) { fclose(f); return ""; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return ""; }
    char* buf = (char*)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return ""; }
    size_t n = (sz > 0) ? fread(buf, 1, (size_t)sz, f) : 0;
    fclose(f);
    buf[n] = '\0';

    if (nami_asset_cache_count < NAMI_ASSET_CACHE_MAX && nami_asset_cache_total + n <= NAMI_ASSET_CACHE_MAX_TOTAL) {
        size_t plen = strlen(path);
        char* pcopy = (char*)malloc(plen + 1);
        if (pcopy) {
            memcpy(pcopy, path, plen + 1);
            nami_asset_cache[nami_asset_cache_count].path = pcopy;
            nami_asset_cache[nami_asset_cache_count].content = buf;
            nami_asset_cache[nami_asset_cache_count].len = n;
            nami_asset_cache_count++;
            nami_asset_cache_total += n;
            return buf;
        }
    }

    static char* last_uncached = NULL;
    free(last_uncached);
    last_uncached = buf;
    return last_uncached;
}

static inline int64_t nami_fs_load_bin(const char* path) {
    free(nami_fs_bin_buf);
    nami_fs_bin_buf = NULL;
    nami_fs_bin_len = 0;
    nami_fs_bin_cap = 0;
    if (!path) return -1;
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    long sz = ftell(f);
    if (sz < 0 || sz > 8 * 1024 * 1024) { fclose(f); return -1; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return -1; }
    if (sz == 0) { fclose(f); return 0; }
    nami_fs_bin_buf = (unsigned char*)malloc((size_t)sz);
    if (!nami_fs_bin_buf) { fclose(f); return -1; }
    size_t n = fread(nami_fs_bin_buf, 1, (size_t)sz, f);
    fclose(f);
    nami_fs_bin_len = n;
    nami_fs_bin_cap = (size_t)sz;
    return (int64_t)n;
}

static inline int64_t nami_fs_get_bin_byte(int64_t idx) {
    if (!nami_fs_bin_buf || idx < 0 || (size_t)idx >= nami_fs_bin_len) return 0;
    return (int64_t)nami_fs_bin_buf[idx];
}

static inline void nami_fs_write_begin(void) {
    nami_fs_bin_len = 0;
}

static inline int nami_fs_write_push(int64_t b) {
    if (nami_fs_bin_len >= nami_fs_bin_cap) {
        size_t ncap = (nami_fs_bin_cap == 0) ? 4096 : nami_fs_bin_cap * 2;
        if (ncap > 8 * 1024 * 1024) return -1;
        unsigned char* nb = (unsigned char*)realloc(nami_fs_bin_buf, ncap);
        if (!nb) return -1;
        nami_fs_bin_buf = nb;
        nami_fs_bin_cap = ncap;
    }
    nami_fs_bin_buf[nami_fs_bin_len++] = (unsigned char)(b & 0xFF);
    return 0;
}

static inline int nami_fs_write_commit(const char* path) {
    if (!path) return -1;
    FILE* f = fopen(path, "wb");
    if (!f) return -1;
    size_t wrote = (nami_fs_bin_len > 0) ? fwrite(nami_fs_bin_buf, 1, nami_fs_bin_len, f) : 0;
    fclose(f);
    return (wrote == nami_fs_bin_len) ? 0 : -1;
}

static inline const char* nami_escape_html_attr(const char* s) {
    static char* last_buf = NULL;
    free(last_buf);
    last_buf = NULL;
    if (!s) return "";
    size_t slen = strlen(s);
    if (slen == 0) return "";
    size_t out_len = 0;
    for (size_t i = 0; i < slen; i++) {
        char c = s[i];
        if (c == '&') out_len += 5;       /* &amp; */
        else if (c == '"') out_len += 6;  /* &quot; */
        else if (c == '\'') out_len += 5; /* &#39; */
        else if (c == '<') out_len += 4;  /* &lt; */
        else if (c == '>') out_len += 4;  /* &gt; */
        else out_len += 1;
    }
    last_buf = (char*)malloc(out_len + 1);
    if (!last_buf) return "";
    char* w = last_buf;
    for (size_t i = 0; i < slen; i++) {
        char c = s[i];
        if (c == '&') { memcpy(w, "&amp;", 5); w += 5; }
        else if (c == '"') { memcpy(w, "&quot;", 6); w += 6; }
        else if (c == '\'') { memcpy(w, "&#39;", 5); w += 5; }
        else if (c == '<') { memcpy(w, "&lt;", 4); w += 4; }
        else if (c == '>') { memcpy(w, "&gt;", 4); w += 4; }
        else { *w++ = c; }
    }
    *w = '\0';
    return last_buf;
}

static inline int nami_csv_has_key(const char* csv, const char* key, size_t klen) {
    if (!csv || !key || klen == 0) return 0;
    const char* p = csv;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        if (*p == '\0') break;
        const char* start = p;
        while (*p && *p != ',') p++;
        const char* end = p;
        while (end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
        if ((size_t)(end - start) == klen && memcmp(start, key, klen) == 0) {
            return 1;
        }
    }
    return 0;
}

static inline const char* nami_skip_ws(const char* p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

static inline const char* nami_scan_json_string(const char* p) {
    if (*p != '"') return NULL;
    p++;
    while (*p) {
        if (*p == '\\') {
            p++;
            if (*p == '\0') return NULL;
            p++;
        } else if (*p == '"') {
            return p + 1;
        } else {
            p++;
        }
    }
    return NULL;
}

static inline const char* nami_scan_json_value(const char* p) {
    p = nami_skip_ws(p);
    if (*p == '"') return nami_scan_json_string(p);
    if (*p == '{' || *p == '[') {
        int depth = 0;
        while (*p) {
            if (*p == '"') {
                p = nami_scan_json_string(p);
                if (!p) return NULL;
                continue;
            }
            if (*p == '{' || *p == '[') depth++;
            else if (*p == '}' || *p == ']') {
                depth--;
                if (depth == 0) return p + 1;
            }
            p++;
        }
        return NULL;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
        p++;
    }
    return p;
}

static inline const char* nami_json_filter_top_level(const char* json, const char* csv_keys) {
    static char* last_buf = NULL;
    free(last_buf);
    last_buf = NULL;
    if (!json || !csv_keys || csv_keys[0] == '\0') return json ? json : "{}";

    const char* p = nami_skip_ws(json);
    if (*p != '{') return json;
    p++;

    size_t len = 0, cap = 0;
    nami_kb_raw_append(&last_buf, &len, &cap, "{");
    int first = 1;

    while (*p) {
        p = nami_skip_ws(p);
        if (*p == '}') {
            nami_kb_raw_append(&last_buf, &len, &cap, "}");
            return last_buf ? last_buf : "{}";
        }
        if (*p != '"') {
            return json; /* invalid JSON -> safe fallback */
        }
        const char* key_start = p + 1;
        const char* key_end_quote = nami_scan_json_string(p);
        if (!key_end_quote) return json;
        size_t klen = (size_t)((key_end_quote - 1) - key_start);

        p = nami_skip_ws(key_end_quote);
        if (*p != ':') return json;
        p = nami_skip_ws(p + 1);

        const char* val_start = p;
        const char* val_end = nami_scan_json_value(val_start);
        if (!val_end) return json;

        if (nami_csv_has_key(csv_keys, key_start, klen)) {
            if (!first) nami_kb_raw_append(&last_buf, &len, &cap, ",");
            first = 0;
            size_t entry_len = (size_t)(key_end_quote - (key_start - 1));
            size_t val_len = (size_t)(val_end - val_start);
            size_t need = len + entry_len + 1 + val_len + 2;
            if (need > cap) {
                size_t ncap = (cap == 0) ? 256 : cap;
                while (ncap < need) ncap *= 2;
                char* nb = (char*)realloc(last_buf, ncap);
                if (!nb) return json;
                last_buf = nb;
                cap = ncap;
            }
            memcpy(last_buf + len, key_start - 1, entry_len);
            len += entry_len;
            last_buf[len++] = ':';
            memcpy(last_buf + len, val_start, val_len);
            len += val_len;
            last_buf[len] = '\0';
        }

        p = nami_skip_ws(val_end);
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p == '}') {
            nami_kb_raw_append(&last_buf, &len, &cap, "}");
            return last_buf ? last_buf : "{}";
        }
        return json;
    }
    return json;
}

#endif /* NAMI_KANBAN_DB_H */
