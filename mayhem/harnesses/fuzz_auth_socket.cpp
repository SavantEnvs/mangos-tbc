// Fuzz the realmd authentication protocol (src/realmd/AuthSocket.cpp).
//
// The fuzz input is the byte stream a client sends to realmd: a real AuthSocket
// is accepted on a loopback TCP connection, exactly as realmd's AsyncListener
// does, the input is written by the peer, the peer shuts down its write side,
// and the io_context is polled until no handler is ready. Every command the
// server dispatches (logon/reconnect challenge + proof, realm list, xfer) is
// reachable. LoginDatabase is a real SQLite database (realmd built with
// -DSQLITE=ON) holding one account (FUZZ) and one realm; it is reset before
// each input so every input starts from the same state.
#include "Common.h"
#include "Database/DatabaseEnv.h"
#include "Log/Log.h"
#include "AuthSocket.h"
#include "RealmList.h"

#include <boost/asio.hpp>
#include <sqlite3.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <string>

DatabaseType LoginDatabase;

static boost::asio::io_context* g_ctx;
static boost::asio::ip::tcp::acceptor* g_acceptor;
static std::string g_dbpath;

static const char* kSchema =
    "PRAGMA journal_mode=WAL; PRAGMA synchronous=OFF;"
    "DROP TABLE IF EXISTS account; DROP TABLE IF EXISTS account_banned; DROP TABLE IF EXISTS ip_banned;"
    "DROP TABLE IF EXISTS realmlist; DROP TABLE IF EXISTS realmcharacters; DROP TABLE IF EXISTS account_logons;"
    "CREATE TABLE account (id INTEGER PRIMARY KEY, username TEXT NOT NULL DEFAULT '', gmlevel INTEGER NOT NULL DEFAULT 0,"
    " sessionkey TEXT, v TEXT, s TEXT, token TEXT, email TEXT, joindate TEXT, lockedIp TEXT NOT NULL DEFAULT '0.0.0.0',"
    " failed_logins INTEGER NOT NULL DEFAULT 0, locked INTEGER NOT NULL DEFAULT 0, last_module TEXT, module_day INTEGER DEFAULT 0,"
    " active_realm_id INTEGER DEFAULT 0, expansion INTEGER NOT NULL DEFAULT 1, mutetime INTEGER DEFAULT 0, locale TEXT, os TEXT,"
    " platform TEXT, flags INTEGER NOT NULL DEFAULT 0);"
    "CREATE TABLE account_banned (account_id INTEGER, banned_at INTEGER, expires_at INTEGER, banned_by TEXT, reason TEXT, active INTEGER DEFAULT 1);"
    "CREATE TABLE ip_banned (ip TEXT, banned_at INTEGER, expires_at INTEGER, banned_by TEXT, reason TEXT);"
    "CREATE TABLE realmlist (id INTEGER PRIMARY KEY, name TEXT, address TEXT, port INTEGER, icon INTEGER, realmflags INTEGER,"
    " timezone INTEGER, allowedSecurityLevel INTEGER, population REAL, realmbuilds TEXT);"
    "CREATE TABLE realmcharacters (realmid INTEGER, acctid INTEGER, numchars INTEGER);"
    "CREATE TABLE account_logons (id INTEGER PRIMARY KEY, accountId INTEGER, ip TEXT, loginTime TEXT, loginSource INTEGER);"
    "INSERT INTO account (id, username, gmlevel, v, s) VALUES (1, 'FUZZ', 0,"
    " '6B2D7E8F2C4A5D9E1F3B6C8A0D2E4F6A8B0C2D4E6F8A0B2C4D6E8F0A2B4C6D8E',"
    " 'B0C2D4E6F8A0B2C4D6E8F0A2B4C6D8E0F2A4B6C8D0E2F4A6B8C0D2E4F6A8B0C2');"
    "INSERT INTO realmcharacters VALUES (1, 1, 2);"
    "INSERT INTO realmlist VALUES (1, 'Fuzz', '127.0.0.1', 8085, 1, 0, 1, 0, 0, '8606');";

static void ResetDatabase()
{
    sqlite3* db = nullptr;
    if (sqlite3_open(g_dbpath.c_str(), &db) != SQLITE_OK)
        abort();
    char* err = nullptr;
    if (sqlite3_exec(db, kSchema, nullptr, nullptr, &err) != SQLITE_OK)
    {
        fprintf(stderr, "schema: %s\n", err ? err : "?");
        abort();
    }
    sqlite3_close(db);
}

extern "C" int LLVMFuzzerInitialize(int* /*argc*/, char*** /*argv*/)
{
    const char* tmp = getenv("TMPDIR");
    std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/mangos_realmd_XXXXXX";
    char* dir = mkdtemp(&tmpl[0]);
    if (!dir)
        abort();
    g_dbpath = std::string(dir) + "/realmd.db";
    ResetDatabase();
    if (!LoginDatabase.Initialize(g_dbpath.c_str()))
        abort();
    sRealmList.Initialize(0);
    g_ctx = new boost::asio::io_context();
    g_acceptor = new boost::asio::ip::tcp::acceptor(*g_ctx,
        boost::asio::ip::tcp::endpoint(boost::asio::ip::make_address("127.0.0.1"), 0));
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    ResetDatabase();
    boost::asio::ip::tcp::socket client(*g_ctx);
    client.connect(g_acceptor->local_endpoint());
    std::shared_ptr<AuthSocket> sock = std::make_shared<AuthSocket>(*g_ctx);
    g_acceptor->accept(sock->GetAsioSocket());
    sock->Start();

    client.non_blocking(true);
    size_t off = 0;
    boost::system::error_code ec;
    char sink[4096];
    while (off < size)
    {
        size_t n = client.write_some(boost::asio::buffer(data + off, size - off), ec);
        if (!ec)
            off += n;
        else if (ec != boost::asio::error::would_block)
            break;
        g_ctx->poll();
        while (client.read_some(boost::asio::buffer(sink), ec) > 0) {}
    }
    client.shutdown(boost::asio::ip::tcp::socket::shutdown_send, ec);
    for (;;)
    {
        size_t ran = g_ctx->poll();
        size_t got = 0;
        while (size_t n = client.read_some(boost::asio::buffer(sink), ec))
            got += n;
        if (ran == 0 && got == 0)
            break;
    }
    sock->Close();
    sock.reset();
    client.close(ec);
    g_ctx->poll();
    g_ctx->restart();
    return 0;
}
