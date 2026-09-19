#!/usr/bin/env python3
# schipmyserver
# Copyright (c) 1988 Eurico Schmidt <euricoalvesschmidt@gmail.com>
# All rights reserved.
#
# PROPRIETARY AND CONFIDENTIAL:
# This software and associated documentation are the proprietary property of
# Eurico Schmidt. Unauthorized copying, reverse engineering, decompilation,
# distribution, or public display of this file or compiled binaries, via any
# medium, is strictly prohibited without prior written permission.
#
# Provided under the terms of the Evaluation & Commercial License.
# See LICENSE in the repository root for details.

"""
Benchmark suite matching bench.c / benchpg.c for MSSQL (TDS 7.4).
Supports Microsoft SQL Server 2022 and SchipMyServer TDS endpoint.
"""
import sys
import time
import argparse
import pymssql

SEED_INITIAL = 88172645463325252
semente = SEED_INITIAL

def seed_reset():
    global semente
    semente = SEED_INITIAL

def xorshift():
    global semente
    semente = (semente ^ ((semente << 13) & 0xFFFFFFFFFFFFFFFF)) & 0xFFFFFFFFFFFFFFFF
    semente = (semente ^ ((semente >> 7)  & 0xFFFFFFFFFFFFFFFF)) & 0xFFFFFFFFFFFFFFFF
    semente = (semente ^ ((semente << 17) & 0xFFFFFFFFFFFFFFFF)) & 0xFFFFFFFFFFFFFFFF
    return semente

NITENS = 1000

def parse_args():
    parser = argparse.ArgumentParser(description="Benchmark MSSQL / SchipMSSQL")
    parser.add_argument("-s", "--server", default="127.0.0.1", help="Host / IP")
    parser.add_argument("-P", "--port", type=int, default=1433, help="Port (1433 or 1416)")
    parser.add_argument("-u", "--user", default="sa", help="User")
    parser.add_argument("-p", "--password", default="", help="Password")
    parser.add_argument("-d", "--db", default="bench", help="Database")
    parser.add_argument("-n", "--rows", type=int, default=20000, help="Rows (N)")
    parser.add_argument("-r", "--reps", type=int, default=3, help="Repetitions (R)")
    parser.add_argument("-l", "--label", default="MSSQL", help="Report label")
    parser.add_argument("-c", "--create", action="store_true", help="Create tables")
    return parser.parse_args()

def cria_esquema(cur):
    try:
        cur.execute("DROP TABLE IF EXISTS history")
    except Exception:
        pass
    try:
        cur.execute("DROP TABLE IF EXISTS items")
    except Exception:
        pass
    cur.execute("""
        CREATE TABLE history (
            itemid BIGINT NOT NULL,
            clock  INT NOT NULL,
            value  FLOAT NOT NULL,
            ns     INT NOT NULL
        )
    """)
    cur.execute("CREATE INDEX ix_history_itemid ON history (itemid)")
    cur.execute("CREATE INDEX ix_history_clock ON history (clock)")

    cur.execute("""
        CREATE TABLE items (
            itemid BIGINT NOT NULL UNIQUE,
            hostid BIGINT NOT NULL,
            name   VARCHAR(128) NOT NULL
        )
    """)
    cur.execute("CREATE INDEX ix_items_hostid ON items (hostid)")

def popula_items(cur):
    try:
        cur.execute("DELETE FROM items WHERE itemid > 0")
    except Exception:
        pass
    for i in range(1, NITENS + 1):
        try:
            cur.execute(f"INSERT INTO items (itemid,hostid,name) VALUES ({i},{i % 50 + 1},'item de teste {i}')")
        except Exception:
            pass

def limpa_history(cur):
    try:
        cur.execute("DELETE FROM history WHERE clock > 0")
    except Exception:
        pass

def w_insert_auto(cur, N):
    seed_reset()
    for i in range(N):
        it = (xorshift() % NITENS) + 1
        sql = f"INSERT INTO history (itemid,clock,value,ns) VALUES ({it},{1700000000 + i},{i % 1000}.{i % 10000:04d},{i % 999999})"
        cur.execute(sql)
    return N

def w_insert_trans(cur, N):
    seed_reset()
    cur.execute("BEGIN TRANSACTION")
    for i in range(N):
        it = (xorshift() % NITENS) + 1
        sql = f"INSERT INTO history (itemid,clock,value,ns) VALUES ({it},{1700000000 + i},{i % 1000}.{i % 10000:04d},{i % 999999})"
        cur.execute(sql)
    cur.execute("COMMIT TRANSACTION")
    return N

def w_select_pk(cur, N, Npt):
    achou = 0
    for i in range(Npt):
        clock = 1700000000 + (i * 7) % N
        cur.execute(f"SELECT value,ns FROM history WHERE clock = {clock}")
        row = cur.fetchone()
        if row:
            achou += 1
    return achou

def w_select_range(cur, Npt):
    achou = 0
    for i in range(Npt // 10):
        itemid = i % NITENS + 1
        cur.execute(f"SELECT TOP 100 clock,value FROM history WHERE itemid = {itemid}")
        rows = cur.fetchall()
        achou += len(rows)
    return achou

def w_count(cur, Npt):
    achou = 0
    for i in range(Npt // 10):
        itemid = i % NITENS + 1
        cur.execute(f"SELECT COUNT(*) FROM history WHERE itemid = {itemid}")
        row = cur.fetchone()
        if row:
            achou += 1
    return achou

def w_join(cur, Npt):
    achou = 0
    for i in range(Npt // 20):
        itemid = i % NITENS + 1
        cur.execute(f"SELECT TOP 50 h.clock,h.value,i.name FROM history h JOIN items i ON h.itemid = i.itemid WHERE h.itemid = {itemid}")
        rows = cur.fetchall()
        achou += len(rows)
    return achou

def w_join_inv(cur, Npt):
    achou = 0
    for i in range(Npt // 20):
        itemid = i % NITENS + 1
        cur.execute(f"SELECT TOP 50 h.clock,h.value,i.name FROM history h JOIN items i ON h.itemid = i.itemid WHERE i.itemid = {itemid}")
        rows = cur.fetchall()
        achou += len(rows)
    return achou

def w_update(cur, N, Npt, rodada):
    afetadas = 0
    for i in range(Npt):
        clock = 1700000000 + (i * 7) % N
        ns = i + rodada * 1000000
        cur.execute(f"UPDATE history SET ns = {ns} WHERE clock = {clock}")
        afetadas += cur.rowcount if cur.rowcount > 0 else 1
    return afetadas

def w_delete(cur, Npt):
    afetadas = 0
    for i in range(Npt):
        clock = 1700000000 + i
        cur.execute(f"DELETE FROM history WHERE clock = {clock}")
        afetadas += cur.rowcount if cur.rowcount > 0 else 1
    return afetadas

def w_rollback(cur):
    K = 200
    voltas = 20
    for v in range(voltas):
        cur.execute("BEGIN TRANSACTION")
        for i in range(K):
            it = i % NITENS + 1
            clock = 1900000000 + v * K + i
            cur.execute(f"INSERT INTO history (itemid,clock,value,ns) VALUES ({it},{clock},1.5,{i})")
        cur.execute("ROLLBACK TRANSACTION")
    return K * voltas

def mede(nome, ops, prep_fn, run_fn, R):
    tempos = []
    conf = 0
    for i in range(R):
        if prep_fn:
            prep_fn()
        t0 = time.monotonic()
        conf = run_fn(i)
        t1 = time.monotonic()
        tempos.append(t1 - t0)
    tempos.sort()
    med_seg = tempos[R // 2]
    med_ops = ops / med_seg if med_seg > 0 else 0
    print(f"  {nome:<22} {med_ops:10.0f} op/s  ({med_seg:7.3f} s, {conf})", flush=True)
    return nome, med_ops, med_seg

def main():
    args = parse_args()
    N = args.rows
    R = args.reps
    Npt = 2000

    conn = pymssql.connect(server=args.server, port=args.port, user=args.user, password=args.password, database=args.db, autocommit=True)
    cur = conn.cursor()

    print("\n===============================================================")
    print(f" {args.label} ({args.server}:{args.port}/{args.db})")
    try:
        cur.execute("SELECT @@VERSION")
        ver = cur.fetchone()[0].splitlines()[0]
        print(f" servidor: {ver[:60]}")
    except Exception as e:
        print(f" versao: erro ({e})")
    print(f" N={N} linhas, {R} repeticoes (mediana)")
    print("===============================================================\n")

    if args.create:
        cria_esquema(cur)
    popula_items(cur)

    # Aquecimento
    limpa_history(cur)
    w_insert_trans(cur, N // 4)
    cur.execute("SELECT COUNT(*) FROM history")
    cur.fetchone()
    limpa_history(cur)

    resultados = []
    print("-- escrita --")
    resultados.append(mede("insert autocommit", N, lambda: limpa_history(cur), lambda r: w_insert_auto(cur, N), R))
    resultados.append(mede("insert em transacao", N, lambda: limpa_history(cur), lambda r: w_insert_trans(cur, N), R))

    limpa_history(cur)
    w_insert_trans(cur, N)

    print(f"\n-- leitura ({N} linhas na base) --")
    resultados.append(mede("select pontual", Npt, None, lambda r: w_select_pk(cur, N, Npt), R))
    resultados.append(mede("select faixa (100)", Npt // 10, None, lambda r: w_select_range(cur, Npt), R))
    resultados.append(mede("count(*) filtrado", Npt // 10, None, lambda r: w_count(cur, Npt), R))
    resultados.append(mede("join filtro na 1a", Npt // 20, None, lambda r: w_join(cur, Npt), R))
    resultados.append(mede("join filtro na 2a", Npt // 20, None, lambda r: w_join_inv(cur, Npt), R))

    def recarrega():
        limpa_history(cur)
        w_insert_trans(cur, N)

    print("\n-- alteracao --")
    resultados.append(mede("update por chave", Npt, None, lambda r: w_update(cur, N, Npt, r), R))
    resultados.append(mede("delete por chave", Npt, recarrega, lambda r: w_delete(cur, Npt), R))

    print("\n-- transacao --")
    limpa_history(cur)
    w_insert_trans(cur, N)
    resultados.append(mede("rollback (200x20)", 4000, None, lambda r: w_rollback(cur), R))

    print(f"\n-- resumo {args.label} --")
    for nome, ops, seg in resultados:
        print(f"RESUMO\t{args.label}\t{nome}\t{ops:.0f}\t{seg:.4f}")

    cur.close()
    conn.close()

if __name__ == "__main__":
    main()
