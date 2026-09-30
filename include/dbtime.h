/*
 * include
 *
 * Copyright (c) 1988 Eurico Schmidt <euricoalvesschmidt@gmail.com>
 * All rights reserved.
 *
 * PROPRIETARY AND CONFIDENTIAL:
 * This software and associated documentation are the proprietary property of
 * Eurico Schmidt. Unauthorized copying, reverse engineering, decompilation,
 * distribution, or public display of this file or compiled binaries, via any
 * medium, is strictly prohibited without prior written permission.
 *
 * Provided under the terms of the Evaluation & Commercial License.
 * See LICENSE in the repository root for details.
 */

#ifndef dbtime_h
#define dbtime_h 1

/* =========================================================
 * FLAGS DE FORMATO (Ttime_flg_* / Ttime_mask_*)
 * ========================================================= */
#define Ttime_flg_default       0
#define Ttime_flg_micro         1
#define Ttime_flg_mili          2
#define Ttime_flg_sec           3
#define Ttime_flg_min           4
#define Ttime_flg_xs            5
#define Ttime_flg_hour          6
#define Ttime_flg_hx            7
#define Ttime_flg_hxs           8
#define Ttime_flg_day           9
#define Ttime_flg_weekday       10
#define Ttime_flg_month         11
#define Ttime_flg_dm            12
#define Ttime_flg_year          13
#define Ttime_flg_dmy           14
#define Ttime_flg_ym            15
#define Ttime_flg_ymd           16
#define Ttime_flg_ymdh          17
#define Ttime_flg_ymdhx         18
#define Ttime_flg_ymdhxs        19
#define Ttime_flg_xml           20  /* "%A-%m-%d%T%h:%x:%s"          */
#define Ttime_flg_firebird      21  /* "%d-%M-%A %h:%x:%s"           */
#define Ttime_flg_html          22  /* "%w, %d %M %A %h:%m:%s GMT"   */
#define Ttime_flg_max           23

#define Ttime_flg_first_day     32
#define Ttime_flg_last_day      33
#define Ttime_flg_months        34
#define Ttime_flg_dec_month     35
#define Ttime_flg_inc_month     36
#define Ttime_flg_first_year_day 37
#define Ttime_flg_dec_year      38
#define Ttime_flg_inc_year      39
#define Ttime_flg_last_year_day 40

#define Ttime_mask              63

#define Ttime_bit_mask          0x0040
#define Ttime_bit_year          0x0080
#define Ttime_bit_date          0x0100
#define Ttime_bit_hour          0x1000
#define Ttime_bit_time          0x2000
#define Ttime_bit_gmt           0x4000

#define Ttime_mask_hx           (Ttime_bit_mask | Ttime_flg_hx)
#define Ttime_mask_hxs          (Ttime_bit_mask | Ttime_flg_hxs)
#define Ttime_mask_dm           (Ttime_bit_mask | Ttime_flg_dm)
#define Ttime_mask_dmy          (Ttime_bit_mask | Ttime_flg_dmy)
#define Ttime_mask_dma          (Ttime_bit_mask | Ttime_bit_year | Ttime_flg_dmy)
#define Ttime_mask_ym           (Ttime_bit_mask | Ttime_flg_ym)
#define Ttime_mask_ymd          (Ttime_bit_mask | Ttime_flg_ymd)
#define Ttime_mask_ymdh         (Ttime_bit_mask | Ttime_flg_ymdh)
#define Ttime_mask_ymdhx        (Ttime_bit_mask | Ttime_flg_ymdhx)
#define Ttime_mask_ymdhxs       (Ttime_bit_mask | Ttime_flg_ymdhxs)

#define Ttime_flg_dma           (Ttime_flg_dmy | Ttime_bit_year)
#define Ttime_flg_amd           (Ttime_flg_ymd | Ttime_bit_year)

#define DT_MASK_sql             (Ttime_mask_ymd | Ttime_bit_date)
#define DT_MASK_f_amdhxs        (Ttime_mask_ymdhxs | Ttime_bit_year)

/* =========================================================
 * CONSTANTES DE TEMPO
 * ========================================================= */
#define Ttime_timeinit          719544
#define Ttime_secsday           86400
#define Ttime_secshour          3600
#define Ttime_secsmin           60

/* =========================================================
 * MACROS DE ACESSO A Ttime (YYYYMMDDHHMMSS como Tlong)
 *
 *   Ttime ts = 20240415143022LL;
 *   TTIME_DATE(ts) -> 20240415  (Tdate)
 *   TTIME_H(ts)    -> 14
 *   TTIME_M(ts)    -> 30
 *   TTIME_S(ts)    -> 22
 *   TTIME_MAKE(data, h, m, s) -> Ttime
 * ========================================================= */
#define TTIME_SCALE             1000000LL
#define TTIME_DATE(ts)          ((Tdate)((ts) / TTIME_SCALE))
#define TTIME_HFULL(ts)         ((long)((ts)  % TTIME_SCALE))
#define TTIME_H(ts)             ((int)(TTIME_HFULL(ts) / 10000))
#define TTIME_M(ts)             ((int)((TTIME_HFULL(ts) / 100) % 100))
#define TTIME_S(ts)             ((int)(TTIME_HFULL(ts) % 100))
#define TTIME_MAKE(d,h,m,s)     ((Ttime)(d)*TTIME_SCALE + (h)*10000 + (m)*100 + (s))

/* =========================================================
 * MACROS DE CONVENIENCIA
 * ========================================================= */

/* data de hoje como Tdate (YYYYMMDD) */
#define Tdate_today             Ttime_2date(Ttime_now(), Tschiptree_ok)

/* =========================================================
 * PROTOTIPOS - dbtime.c
 * ========================================================= */

/* --- Serial (dias prolepticos) --- */
Tserial Tdate_serial(Tdate data);
Tdate   Tserial_date(Tserial serial);

/* --- Formatacao --- */
Tchar  *Tdate_format(Tchar *buf, Tlong t, Tshort fmt, Tchar *mask);
Tchar  *Tdate_format_buf(Tchar *buf, size_t size, Tlong t, Tshort fmt, const Tchar *mask);
Tchar  *Ttime_format(Tchar *buf, Ttime ts, Tshort fmt);
Tchar  *Ttime_to_iso(Tchar *buf, size_t size, Ttime ts, Tbool t_sep);
Tchar  *Tdate_to_iso(Tchar *buf, size_t size, Tdate d);

/* --- Aritmetica e componentes de Tdate --- */
Tdate   Tdate_calc(Tdate data, Tint dias, Tshort flg);
Tdate   Tdate_first_day(Tdate data);
Tdate   Tdate_last_day(Tdate data);
Tint    Tdate_diff(Tdate d1, Tdate d2);
Tbool   Tdate_bisexto(Tint ano);
Tshort  Tdate_days_month(Tint yyyymm);
Tshort  Tdate_quarter(Tdate data);
Tshort  Tdate_week(Tdate data, Tint *ano_iso);
Tint    GetAge(Tdate data, Tdate data1, Tshort flg);
Tshort	Calendario(Tdate *, Tshort, Tshort, int *, int *, int *);

/* --- Parsing --- */
Tdate   Tdate_parse(Tchar *str, Tshort fmt);
Ttime   Ttime_parse(Tchar *str);

/* --- Ttime (YYYYMMDDHHMMSS como Tlong) --- */
Tdate   Ttime_2date(Ttime ts, Tint flg);
Ttime   Ttime_make(Tint ano, Tint mes, Tint dia, Tint hora, Tint min, Tint seg);
Ttime   Ttime_now(void);
Ttime   Ttime_today(void);
Tint    Ttime_valid(Tint ano, Tint mes, Tint dia, Tint hora, Tint min, Tint seg);
Tvoid   Ttime_components(Ttime ts, Tint *ano, Tint *mes, Tint *dia,
                          Tint *hora, Tint *min, Tint *seg);
Tlong   Ttime_diff(Ttime t1, Ttime t2);
Ttime   Ttime_from_unix(time_t epoch);
time_t  Ttime_to_unix(Ttime ts);
Ttime   Ttime_add_seconds(Ttime base, Tlong seconds);

/* --- TUI --- */
Tshort  Ttime_select(Ttime *momento, Tshort lin, Tshort col);

/* --- Horarios --- */
Tbool   Tfun_checkhor(time_t t, Thor *horario, Tshort fmt);

/* SQL TIME codec. Separate from Ttime (a calendar timestamp).
 * Values are signed microseconds. No catalog/storage interpretation is implied.
 * parse accepts HH:MM[:SS][.fraction]; MariaDB also accepts day prefixes and
 * compact HHMMSS. PostgreSQL mode implements time WITHOUT time zone only.
 * Range errors return the nearest boundary; invalid input returns zero.
 * MariaDB trailing junk returns Tsql_time_truncated with the parsed value;
 * fractional input beyond six digits returns Tsql_time_fraction_note.
 * Positive statuses are diagnostic bits; the caller must report them. */
#define Tsql_time_mysql 0
#define Tsql_time_postgres 1
#define Tsql_time_round_fraction 2
#define Tsql_time_ok 0
#define Tsql_time_truncated 1
#define Tsql_time_fraction_note 2
#define Tsql_time_invalid (-1)
#define Tsql_time_range (-2)
Tint Tsql_time_parse_value(const Tchar *text, Tint precision, Tint flags, Tlong *micros);
/* Writes canonical text; PostgreSQL mode trims insignificant fractional zeros.
 * Returns length, or ERRO for invalid value/precision/insufficient output space. */
Tint Tsql_time_format_value(Tlong micros, Tint precision, Tint flags, Tchar *out, size_t capacity);

/* PostgreSQL INTERVAL: months/days/microseconds kept apart, same partition
 * PostgreSQL itself uses -- "1 month" has no fixed length, and folding it
 * into days is wrong in any month that isn't exactly 30 days. Parses one or
 * more "quantity unit" pairs plus an optional trailing "[-]HH:MM:SS[.frac]"
 * (full microsecond precision, unlike the coarse whole-second arithmetic in
 * dbsql.c's date +/- INTERVAL), and a trailing "ago" that negates the total.
 * Fractional quantities ("1.5 days") are not accepted. Independent of the
 * SQL executor -- Tvar_fromchar/Tvar_tochar (dbvar.c) call this directly for
 * Type_interval fields, the same layering TIME already uses.
 * Reference: https://www.postgresql.org/docs/17/datatype-datetime.html */
Tbool Tsql_interval_parse_value(const Tchar *text, Tint *months, Tint *days, Tlong *micros);
/* Canonical "postgres" style: "[-]Y year[s] [-]M mon[s] [-]D day[s] [-]HH:MM:SS[.frac]",
 * only the components present, always at least the time part if all others
 * are absent. Returns length, or ERRO for insufficient output space. */
Tint Tsql_interval_format_value(Tint months, Tint days, Tlong micros, Tchar *out, size_t capacity);

/* PostgreSQL TIME WITH TIME ZONE: local time-of-day plus a UTC offset that
 * has to travel WITH the value -- unlike TIMESTAMP WITH TIME ZONE, there is
 * no date to convert against, so the offset can't just be absorbed at DDL
 * time. Offset is seconds east of UTC (negative west), parsed from a
 * trailing "[+-]HH[:MM[:SS]]" or "Z"; a value with no zone suffix defaults
 * to UTC (there is no session TimeZone setting here). Delegates the time
 * portion to Tsql_time_parse_value/Tsql_time_format_value in PostgreSQL
 * mode, so it accepts the same AM/PM grammar. */
Tbool Tsql_timetz_parse_value(const Tchar *text, Tint precision, Tlong *micros, Tint *zone);
/* PostgreSQL always shows the shortest form that round-trips: "-08" for a
 * whole-hour offset, "-08:30" if there are minutes, "-08:30:15" if there
 * are also seconds. Returns length, or ERRO for insufficient output space. */
Tint Tsql_timetz_format_value(Tlong micros, Tint zone, Tint precision, Tchar *out, size_t capacity);

/* TIMESTAMP/DATETIME com fracao de segundo real e TIMESTAMPTZ opcional.
 * Armazenamento: microssegundos desde o epoch Unix (UTC), Tlong puro.
 * "AAAA-MM-DD[ HH:MM:SS[.frac]][+-HH[:MM[:SS]]|Z]" -- a parte de hora e' opcional
 * (falta = meia-noite). Sem `want_tz`, um deslocamento explicito no literal e'
 * DESCARTADO (confirmado contra PostgreSQL 17 real: 'timestamp without time zone'
 * mantem a hora de parede, nao desloca) -- e' o mesmo comportamento do PG real,
 * nao uma limitacao daqui. Com `want_tz`, o deslocamento e' subtraido para
 * converter a UTC antes de guardar; sem deslocamento no literal, assume UTC
 * (mesma politica de Tsql_timetz_parse_value). O codec nao conhece fuso de
 * sessao: o `time_zone` do TIMESTAMP do MySQL e' aplicado por quem chama, com
 * Tsql_tz_to_utc/Tsql_tz_from_utc; o TimeZone do PostgreSQL nao e' aplicado. */
Tbool Tsql_timestamp_parse_value(const Tchar *text, Tint precision, Tbool want_tz, Tlong *micros);
/* Canonico "AAAA-MM-DD HH:MM:SS[.frac]", com "+00" ao final quando `want_tz`
 * (saida UTC; ver a nota acima sobre fuso de sessao). Returns
 * length, or ERRO for insufficient output space. */
Tint Tsql_timestamp_format_value(Tlong micros, Tint precision, Tbool want_tz, Tchar *out, size_t capacity);

/*
 * Fuso horario de sessao (dbtz.c), para o TIMESTAMP do MySQL: coluna marcada
 * com TVAR_TIMESTAMP_MYSQL guarda o instante UTC e e' lida/escrita no fuso
 * da sessao. Zonas vem de /usr/share/zoneinfo; SYSTEM e' /etc/localtime (ou
 * a variavel TZ). `Tsql_tz` zerado e' SYSTEM.
 */
typedef enum { Tsql_tz_system = 0, Tsql_tz_fixed = 1, Tsql_tz_named = 2 } Tsql_tz_kind;
typedef struct {
	Tint	kind;		/* Tsql_tz_kind */
	Tint	offset;		/* segundos a leste de UTC, para Tsql_tz_fixed */
	Tchar	name[64];	/* como deve ser mostrado em @@time_zone */
} Tsql_tz;

/* "SYSTEM", "+HH:MM"/"-HH:MM" ou nome IANA ("America/Sao_Paulo", "UTC").
 * False para zona desconhecida ou fora da faixa -13:59..+14:00. */
Tbool	Tsql_tz_parse(const Tchar *name, Tsql_tz *out);
/* Offset (segundos) vigente num instante UTC / numa hora local. NULL = sessao. */
Tint	Tsql_tz_offset_utc(const Tsql_tz *tz, Tlong utc_secs);
Tint	Tsql_tz_offset_local(const Tsql_tz *tz, Tlong local_secs);
/* Microssegundos: hora local da zona -> UTC, e o inverso. NULL = sessao. */
Tlong	Tsql_tz_to_utc(const Tsql_tz *tz, Tlong local_micros);
Tlong	Tsql_tz_from_utc(const Tsql_tz *tz, Tlong utc_micros);
/* Fuso da sessao corrente; o servidor define antes de cada instrucao. NULL = SYSTEM. */
Tvoid	Tsql_tz_session_set(const Tsql_tz *tz);
const Tsql_tz *Tsql_tz_session(Tvoid);
/* Abreviacao do fuso do sistema agora, para @@system_time_zone. */
Tvoid	Tsql_tz_system_name(Tchar *out, size_t size);

#endif /* dbtime_h */
