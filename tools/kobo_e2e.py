"""End-to-end test of the Kobo sync against the real backend.

A temporary account imports the sample book in the real app (headless
Chromium), which builds and uploads its KEPUB; then this script acts as a Kobo
against the deployed function (supabase/functions/kobo): initialization, library
sync, metadata, download, cover, reading-state reports, a place from "another
device", what our own interface asks (POST atril, its versions 1 and 2), removal.
Everything the test created is deleted at the end.

    SUPABASE_PAT=... python tools/kobo_e2e.py [--url http://localhost:5173]

Needs a short-lived Management API token (see CLAUDE.md, "Applying schema
changes"), Playwright in a throwaway venv and `npm run dev` running in client/.
"""

import argparse
import gzip
import hashlib
import io
import json
import re
import secrets
import time
import uuid
import zipfile
from datetime import datetime, timedelta, timezone

from playwright.sync_api import sync_playwright

from e2e_common import ANON, EPUB, KOBO_UA, URL, check, finish, http, lit, sign_in, sql, temp_account


RELEASE = "https://github.com/juanmaacontreras/ebook-reader/releases/download/kobo"


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--url", default="http://localhost:5173")
    args = ap.parse_args()

    token = secrets.token_urlsafe(32)
    with temp_account() as acc:
        uid, user = acc.uid, acc.headers

        # ---- the app imports the book and builds the KEPUB ----
        print("app: import in headless Chromium")
        with sync_playwright() as p:
            browser = p.chromium.launch()
            page = browser.new_page()
            page.on("console", lambda m: m.type in ("warning", "error") and print("   [app]", m.text))
            sign_in(page, args.url, acc)
            page.set_input_files("input[type=file]", str(EPUB))
            book = None
            for _ in range(90):
                _, _, rows = http("GET", f"{URL}/rest/v1/books?select=id,kepub_path,text_path", headers=user)
                if rows and rows[0].get("kepub_path"):
                    book = rows[0]
                    break
                time.sleep(1)
            browser.close()
        check(book is not None, "the app built and uploaded the KEPUB (kepub_path set)")
        if not book:
            finish()
        bid = book["id"]
        _, _, gz = http("GET", f"{URL}/storage/v1/object/library/{book['text_path']}", headers=user, raw=True)
        manifest = json.loads(gzip.decompress(gz))

        # ---- the Kobo ----
        sql(f"insert into kobo_devices (user_id, token_hash, name) values ({lit(uid)}, {lit(hashlib.sha256(token.encode()).hexdigest())}, 'e2e')")
        base = f"{URL}/functions/v1/kobo/{token}"
        kobo = {"User-Agent": KOBO_UA, "x-kobo-deviceid": "e2e"}

        print("kobo: initialization")
        status, h, init = http("GET", f"{base}/v1/initialization", headers=kobo)
        check(status == 200 and init["Resources"]["library_sync"] == f"{base}/v1/library/sync", "initialization points the library here")
        check(h.get("x-kobo-apitoken") == "e30=", "x-kobo-apitoken header")
        print(f"       resources from: {h.get('x-atril-resources')}; reading services: {init['Resources'].get('reading_services_host')}")

        status, _, bad = http("GET", f"{URL}/functions/v1/kobo/{'x' * 43}/v1/initialization", headers=kobo)
        check(status == 401, "an unknown token is refused")

        print("kobo: library sync")
        status, h, items = http("GET", f"{base}/v1/library/sync", headers=kobo)
        new = [i["NewEntitlement"] for i in items if "NewEntitlement" in i]
        check(status == 200 and len(new) == 1 and new[0]["BookMetadata"]["EntitlementId"] == bid, "the book arrives as a new entitlement")
        cursor = h.get("x-kobo-synctoken")
        check(bool(cursor), "sync token handed to the device")
        status, h, again = http("GET", f"{base}/v1/library/sync", headers={**kobo, "x-kobo-synctoken": cursor})
        check(status == 200 and again == [], "the next sync has nothing new")
        cursor = h.get("x-kobo-synctoken") or cursor

        status, _, meta = http("GET", f"{base}/v1/library/{bid}/metadata", headers=kobo)
        dl = meta[0]["DownloadUrls"][0]
        check(status == 200 and dl["Format"] == "KEPUB" and dl["Size"] > 0, f"metadata: KEPUB, {dl['Size']} bytes")

        status, h, kepub = http("GET", dl["Url"], headers=kobo, raw=True)
        check(status == 200 and len(kepub) == dl["Size"], "download matches the announced size")
        z = zipfile.ZipFile(io.BytesIO(kepub))
        check(z.namelist()[0] == "mimetype" and z.read("mimetype") == b"application/epub+zip", "KEPUB container: mimetype first")
        _, _, kmap = http("GET", f"{URL}/storage/v1/object/library/{uid}/{bid}/kepub.json", headers=user)
        f1 = kmap["files"][1]
        chapter = z.read(f1["p"]).decode()
        sec = next(s for s in manifest["sections"] if s["i"] == f1["i"])
        check(chapter.count('class="koboSpan"') >= len(sec["sentences"]) and 'id="kobo.3.1"' in chapter, f"{f1['p']}: spans for its {len(sec['sentences'])} sentences")

        # The sample book has no cover: one is put in its place, as the app would.
        status, h, img = http("GET", f"{base}/{bid}/300/400/false/image.jpg", headers=kobo, raw=True)
        check(status == 404, "a book without a cover: 404 (not sent to Kobo's image server)")
        jpeg = b"\xff\xd8\xff\xe0" + b"\0" * 60 + b"\xff\xd9"
        http("POST", f"{URL}/storage/v1/object/library/{uid}/{bid}/cover.jpg", jpeg, {**user, "Content-Type": "image/jpeg"})
        # Cloudflare (in front of Supabase) caches *.jpg answers, the 404 too: another size.
        status, h, img = http("GET", f"{base}/{bid}/301/401/false/image.jpg", headers=kobo, raw=True)
        check(status == 200 and img == jpeg, "cover")

        print("kobo: reading on the device")
        # Reports dated after the import (an older one would rightly lose to it).
        imported = sql(f"select updated_at from books where id = {lit(bid)}")[0]["updated_at"]
        now = datetime.fromisoformat(imported).replace(microsecond=0) + timedelta(minutes=11)
        ts = lambda d: d.strftime("%Y-%m-%dT%H:%M:%SZ")

        def report(value: str, minutes: int, status_: str, at: datetime, source: str | None = None):
            body = {"ReadingStates": [{
                "EntitlementId": bid, "LastModified": ts(at),
                "CurrentBookmark": {"LastModified": ts(at), "ProgressPercent": 40, "ContentSourceProgressPercent": 20,
                                    "Location": {"Value": value, "Type": "KoboSpan", "Source": source or f1["p"]}},
                "Statistics": {"LastModified": ts(at), "SpentReadingMinutes": minutes, "RemainingTimeMinutes": 30},
                "StatusInfo": {"LastModified": ts(at), "Status": status_, "TimesStartedReading": 1},
            }]}
            return http("PUT", f"{base}/v1/library/{bid}/state", body, kobo)

        status, _, r = report("kobo.1.1", 0, "Reading", now - timedelta(minutes=10))
        check(status == 200 and r["RequestResult"] == "Success", "first report (book opened) accepted")
        status, _, r = report("kobo.3.2", 5, "Reading", now - timedelta(minutes=5))
        q = f"select section, sentence, cfi, device, fraction from positions where book_id = {lit(bid)}"
        pos = sql(q)[0]
        check(pos["section"] == f1["i"] and pos["sentence"] == 2 and pos["cfi"] == sec["sentences"][2]["c"],
              f"Kobo place kobo.3.2 → sentence 2 of section {f1['i']} with the manifest's CFI")
        check(pos["device"].startswith("kobo:") and abs(pos["fraction"] - 0.4) < 1e-6, "position: device kobo, 40 %")
        st = sql(f"select status from books where id = {lit(bid)}")[0]["status"]
        check(st == "reading", "status: to_read → reading")
        sess = sql(f"select seconds, device_kind, words from reading_sessions where book_id = {lit(bid)}")
        check(len(sess) == 1 and sess[0]["seconds"] == 300 and sess[0]["device_kind"] == "ereader", f"reading session: 5 min on the e-reader ({sess[0]['words'] if sess else 0} words)")

        before = sql(f"select updated_at from positions where book_id = {lit(bid)}")[0]["updated_at"]
        report("kobo.3.2", 7, "Reading", now - timedelta(minutes=2))  # closed at the same place
        after = sql(f"select updated_at from positions where book_id = {lit(bid)}")[0]["updated_at"]
        check(before == after, "the same place reported again doesn't move the position")
        check(len(sql(f"select 1 from reading_sessions where book_id = {lit(bid)}")) == 2, "…but its 2 extra minutes count")

        print("another device moves on")
        s2 = manifest["sections"][-1]
        status, _, out = http("POST", f"{URL}/rest/v1/positions?on_conflict=book_id",
                              {"book_id": bid, "cfi": s2["sentences"][4]["c"], "section": s2["i"], "sentence": 4, "fraction": 0.9,
                               "device": "phone-e2e", "updated_at": datetime.now(timezone.utc).isoformat()},
                              {**user, "Prefer": "resolution=merge-duplicates"})
        check(status < 300, "phone pushes a newer place")
        status, h, items = http("GET", f"{base}/v1/library/sync", headers={**kobo, "x-kobo-synctoken": cursor})
        # As a state alone, or inside the book's entry when the book row changed too
        # (here: its status went to "reading" from the Kobo's report).
        states = [i["ChangedReadingState"]["ReadingState"] for i in items if "ChangedReadingState" in i] \
            + [i["ChangedEntitlement"]["ReadingState"] for i in items if "ChangedEntitlement" in i]
        fl = next(f for f in kmap["files"] if f["i"] == s2["i"])
        check(len(states) == 1 and states[0]["CurrentBookmark"]["Location"] == {"Value": "kobo.5.1", "Type": "KoboSpan", "Source": fl["p"]},
              "the Kobo's next sync points it to the phone's sentence (kobo.5.1)")
        check(states and states[0]["Statistics"].get("SpentReadingMinutes") == 7, "…keeping the Kobo's own reading minutes")
        cursor = h.get("x-kobo-synctoken") or cursor
        # Waking at home: its report gets here before it asks, its old page freshly dated.
        # The phone's place was never handed to it on opening: it must still go as new.
        report("kobo.3.2", 7, "Reading", datetime.now(timezone.utc))
        ahead = lambda g: datetime.fromisoformat(g[0]["CurrentBookmark"]["LastModified"].replace("Z", "+00:00")) > datetime.now(timezone.utc)  # noqa: E731
        status, _, got = http("GET", f"{base}/v1/library/{bid}/state", headers=kobo)
        check(status == 200 and got[0]["CurrentBookmark"]["Location"]["Value"] == "kobo.5.1", "GET state agrees")
        check(ahead(got), "…offered as new although the Kobo's own report is dated after the phone's place")
        _, _, got = http("GET", f"{base}/v1/library/{bid}/state", headers=kobo)
        check(ahead(got), "…and again while it hasn't reported since")
        report("kobo.3.2", 7, "Reading", datetime.now(timezone.utc) - timedelta(seconds=30))  # its page as stamped on opening, sent late
        _, _, got = http("GET", f"{base}/v1/library/{bid}/state", headers=kobo)
        check(ahead(got), "…and after a report stamped before the offer (kobo_log 2026-11-10 15:14)")
        time.sleep(2.1)
        report("kobo.3.2", 7, "Reading", datetime.now(timezone.utc))  # the book closed on its old page
        _, _, got = http("GET", f"{base}/v1/library/{bid}/state", headers=kobo)
        check(ahead(got), "…and after its old page reported again after the offer (kobo_log 2026-11-16 20:08)")
        check(ahead(got) and datetime.fromisoformat(got[0]["CurrentBookmark"]["LastModified"].replace("Z", "+00:00"))
              > datetime.now(timezone.utc) + timedelta(minutes=25), "…dated half an hour ahead")

        pos_q = f"select section, sentence, device from positions where book_id = {lit(bid)}"
        later = lambda: (time.sleep(1.1), datetime.now(timezone.utc))[1]  # noqa: E731 (the device writes whole seconds)
        print("kobo: picked up before taking the phone's place")
        report("kobo.4.1", 8, "Reading", later())  # declined and read on
        pos = sql(pos_q)[0]
        check(pos["device"] == "phone-e2e" and (pos["section"], pos["sentence"]) == (s2["i"], 4),
              "reading on behind the phone's newer place doesn't take it back")
        _, _, got = http("GET", f"{base}/v1/library/{bid}/state", headers=kobo)
        check(got[0]["CurrentBookmark"]["Location"]["Value"] == "kobo.5.1" and not ahead(got),
              "declined and read on: the place with its real time, not offered again")
        report("kobo.5.1", 8, "Reading", later(), fl["p"])
        pos = sql(pos_q)[0]
        check(pos["device"].startswith("kobo:") and (pos["section"], pos["sentence"]) == (s2["i"], 4), "taking the phone's place: in sync")
        report("kobo.3.1", 8, "Reading", later(), fl["p"])
        pos = sql(pos_q)[0]
        check((pos["section"], pos["sentence"]) == (s2["i"], 2), "then a page back on the Kobo goes to everyone")

        print("kobo: ahead of a place moved back elsewhere")
        http("POST", f"{URL}/rest/v1/positions?on_conflict=book_id",
             {"book_id": bid, "cfi": s2["sentences"][1]["c"], "section": s2["i"], "sentence": 1, "fraction": 0.85,
              "device": "phone-e2e", "updated_at": later().isoformat()},
             {**user, "Prefer": "resolution=merge-duplicates"})
        check(sql(pos_q)[0]["device"] == "phone-e2e", "the phone goes back, behind the Kobo")
        report("kobo.1.1", 8, "Reading", later(), fl["p"])
        pos = sql(pos_q)[0]
        check(pos["device"].startswith("kobo:") and (pos["section"], pos["sentence"]) == (s2["i"], 0),
              "the Kobo (it missed nothing: it was ahead) going back further reaches everyone")
        report("kobo.3.1", 8, "Reading", later(), fl["p"])  # back where the next checks expect it

        print("status both ways")
        st = lambda: sql(f"select status from books where id = {lit(bid)}")[0]["status"]  # noqa: E731
        told = lambda: sql(f"select told from kobo_books where book_id = {lit(bid)}")[0]["told"]  # noqa: E731
        first = next(x for x in manifest["sections"] if x["sentences"])
        f0 = next(f for f in kmap["files"] if f["i"] == first["i"])
        cover = f"{bid}!OEBPS!Text/cubierta.xhtml"  # where the device stands after "no leído": no text, no place

        def phone(status_: str | None, section: dict, k: int) -> None:
            at = later().isoformat()
            if status_:
                http("PATCH", f"{URL}/rest/v1/books?id=eq.{bid}", {"status": status_, "finished_at": None, "updated_at": at}, user)
            http("POST", f"{URL}/rest/v1/positions?on_conflict=book_id",
                 {"book_id": bid, "cfi": section["sentences"][k]["c"], "section": section["i"], "sentence": k,
                  "fraction": 0 if k == 0 and section is first else 0.9, "device": "phone-e2e", "updated_at": at},
                 {**user, "Prefer": "resolution=merge-duplicates"})

        phone("to_read", first, 0)  # "Marcar como «Por leer»" in the app: the status, and the place back to the start
        status, h, items = http("GET", f"{base}/v1/library/sync", headers={**kobo, "x-kobo-synctoken": cursor})
        states = [i["ChangedReadingState"]["ReadingState"] for i in items if "ChangedReadingState" in i] \
            + [i["ChangedEntitlement"]["ReadingState"] for i in items if "ChangedEntitlement" in i and "ReadingState" in i["ChangedEntitlement"]]
        check(len(states) == 1 and states[0]["StatusInfo"]["Status"] == "ReadyToRead"
              and states[0]["CurrentBookmark"]["Location"] == {"Value": "kobo.1.1", "Type": "KoboSpan", "Source": f0["p"]},
              "\"Por leer\" in Atril reaches the Kobo's sync as ReadyToRead, at the start of the text")
        check(told() == ["ReadyToRead"], "…and the server notes it told the Kobo so")
        cursor = h.get("x-kobo-synctoken") or cursor
        _, _, got = http("GET", f"{base}/v1/library/{bid}/state", headers=kobo)
        check(got[0]["StatusInfo"]["Status"] == "ReadyToRead", "…and its GET state")
        report("kobo.3.1", 8, "Reading", later(), fl["p"])
        check(st() == "to_read" and told() == ["ReadyToRead"], "the Kobo repeating \"Reading\" at the same place doesn't undo it")
        report("kobo.4.1", 9, "Reading", later(), fl["p"])
        check(st() == "reading" and told() == [], "reading on the Kobo (its place moved) makes it \"Leyendo\" again")
        report("kobo.1.1", 9, "ReadyToRead", later(), cover)
        pos = sql(pos_q)[0]
        check(st() == "to_read" and pos["device"].startswith("kobo:") and (pos["section"], pos["sentence"]) == (first["i"], 0),
              "\"Mark as unread\" on the Kobo → \"Por leer\" in Atril, and the place back to the start")
        report("kobo.4.1", 9, "Reading", later(), fl["p"])
        check(st() == "reading", "opened again on the Kobo → \"Leyendo\"")

        print("kobo: its echo of Atril's own status")
        phone("to_read", first, 0)
        _, _, got = http("GET", f"{base}/v1/library/{bid}/state", headers=kobo)
        check(got[0]["StatusInfo"]["Status"] == "ReadyToRead" and told() == ["ReadyToRead"], "\"Por leer\" on the phone again; the Kobo opens the book and is told")
        k6 = min(6, len(s2["sentences"]) - 1)
        phone("reading", s2, k6)  # then read on the phone: "Leyendo", further on
        report("kobo.1.1", 9, "ReadyToRead", later(), cover)  # the Kobo says it took "Por leer" (its next sync)
        pos = sql(pos_q)[0]
        check(st() == "reading" and pos["device"] == "phone-e2e" and (pos["section"], pos["sentence"]) == (s2["i"], k6),
              "the Kobo saying later it took «Por leer» doesn't undo the reading done on the phone since")
        check(told() == [], "…and that echo is done with")

        print("kobo: what our interface asks (POST atril)")
        uuid4 = lambda: str(uuid.uuid4())  # noqa: E731

        def talk(**more):
            return http("POST", f"{base}/atril", {"atril": 1, "version": 1, "words": False, "marks": [], "gone": [], "read": [], **more}, kobo)

        def ends(k: int) -> tuple[str, str]:  # where a sentence of that chapter begins and ends, as the Kobo says it: paths of the document
            parent, a, b = re.fullmatch(r"epubcfi\([^!]*!([^!]*)\)", re.sub(r"\[[^\]]*\]", "", s2["sentences"][k]["c"]))[1].split(",")
            return parent + a, parent + b

        (a1, b1), (a2, b2) = ends(1), ends(2)
        half = f"{a1.rsplit(':', 1)[0]}:{int(a1.rsplit(':', 1)[1]) + 3}"
        mark = lambda **m: {"id": uuid4(), "book": bid, "file": fl["p"], "text": "palabra", "note": "", "made": ts(later()), "n": 2, "n2": 2,  # noqa: E731
                            "start": a1, "start2": a1, "from": half, "to": b1, **m}
        one, two, off = mark(), mark(text="dos oraciones", n2=3, start2=a2, to=b2, note="una nota"), mark(text="otra", start="/4/2/99:0")
        t1 = later()
        phone(None, s2, 3)
        http("POST", f"{URL}/rest/v1/reading_sessions", {"id": uuid4(), "book_id": bid, "kind": "read", "device": "phone-e2e", "device_kind": "phone", "started_at": ts(t1), "ended_at": ts(t1), "seconds": 60}, user)
        status, _, r = talk(book=bid, here={"file": fl["p"], "n": 2, "when": ts(t1)}, zone=-180, marks=[one, two, off],
                            read=[{"id": uuid4(), "book": bid, "from": ts(t1 - timedelta(minutes=4)), "to": ts(t1), "words": 800, "seconds": 240}])
        check(status == 200 and r["atril"] == 1 and {one["id"], two["id"], off["id"]} <= set(r["done"]) and len(r["done"]) == 4, "what was marked and read is taken, each thing by its id")
        check((r["place"] or {}).get("n") == 4 and r["place"]["file"] == fl["p"] and r["place"]["newer"] and r["place"]["by"] == "phone", "the phone's newer place comes in the same answer")
        rows = {x["id"]: x for x in sql(f"select id, cfi, text, note, color, section from highlights where book_id = {lit(bid)}")}
        path = lambda cfi: re.sub(r"\[[^\]]*\]", "", cfi)  # noqa: E731
        check(rows[one["id"]]["color"] == "blue" and rows[two["id"]]["color"] == "green" and rows[two["id"]]["note"] == "una nota" and rows[one["id"]]["section"] == s2["i"], "highlights: a word in blue, a phrase in green, with its note")
        check(half.rsplit(":", 1)[1] in rows[one["id"]]["cfi"] and path(rows[off["id"]]["cfi"]) == path(s2["sentences"][1]["c"]), "…to the letter; the whole sentence when both don't see the chapter alike")
        want = sql(f"select sum(seconds)::int s from reading_sessions where book_id = {lit(bid)}")[0]["s"]
        sm = r["summary"]
        today = datetime.now(timezone(timedelta(hours=-3))).weekday()
        check(len(sm["days"]) == today + 1 and sum(sm["days"]) == want and sm["known"].get(bid) == 9, f"summary: {want} s read, and the Kobo's 9 minutes known")
        check(any(x["book"] == bid and x["seconds"] == want for x in sm["books"]) and sm["last"]["book"] == bid, "…with the book's own hours, and the last sitting")
        twin = mark()                                           # the same word at the same place, by another id: as if both devices had kept it
        _, _, r = talk(book=bid, here={"file": fl["p"], "n": 2, "when": ts(t1)}, seen=r["place"]["at"], words=True, marks=[one, twin], gone=[{"id": two["id"], "when": ts(later())}])
        check(r["place"] is None and "summary" not in r and set(r["done"]) == {one["id"], two["id"], twin["id"]}, "told once: the same place isn't told again, and sending a mark twice does no harm")
        check({w["text"] for w in r["words"]} == {"palabra", "otra"}, "the words kept, for the asleep screen")
        left = {x["id"]: x["deleted"] for x in sql(f"select id, deleted from highlights where book_id = {lit(bid)}")}
        check(left == {one["id"]: False, two["id"]: True, off["id"]: False}, "a mark taken off the Kobo goes from Atril; one kept on two devices is there once")
        status, _, _ = http("POST", f"{base}/atril", {"atril": 9}, kobo)
        check(status == 400, "a contract it doesn't know is refused")
        # The interface in the last release: the function looks for it once an hour, after answering.
        status, _, last = http("GET", RELEASE + "/kobo.json")
        if status == 200:
            offer = {k: last[k] for k in ("n", "what", "size", "sha256")}
            for _ in range(10):
                update = talk()[2]["update"]
                if update:
                    break
                time.sleep(2)
            check(update == offer, f"version {offer['n']} of the interface is offered to version 1")
            check(talk(version=offer["n"])[2]["update"] is None, "…and not to the one that has it")
            status, _, package = http("GET", f"{base}/atril/package", headers=kobo, raw=True)
            check(status == 200 and len(package) == offer["size"] and hashlib.sha256(package).hexdigest() == offer["sha256"], "…and its package comes whole through the function")

        print("kobo: every place and every highlight, both ways (its version 2)")

        def talk2(**more):
            status_, _, r_ = talk(version=2, **{"places": [], "fresh": [], **more})
            if status_ != 200:
                check(False, f"POST atril: {status_}")
            return r_

        r = talk2(fresh=[bid])
        came = {m["id"]: m for m in r["marks"]}
        check(set(came) == {one["id"], off["id"]} and r["known"] == [bid] and not r["more"], "a book whose highlights it never had: all of them come, not the one taken away")
        check(came[one["id"]]["file"] == fl["p"] and came[one["id"]]["from"] == half and came[one["id"]]["to"] == b1, "…each with its ends as the Kobo names them")
        since, new = r["since"], uuid4()
        at = datetime.now(timezone.utc).isoformat()
        http("POST", f"{URL}/rest/v1/highlights", {"id": new, "book_id": bid, "cfi": s2["sentences"][3]["c"], "section": s2["i"], "text": s2["sentences"][3]["t"], "color": "yellow",
                                                   "created_at": at, "updated_at": at}, user)
        r = talk2(since=since)
        got = next((m for m in r["marks"] if m["id"] == new), {})
        check((got.get("from"), got.get("to")) == ends(3) and got.get("text") == s2["sentences"][3]["t"], "a highlight made on the phone comes in the next answer")
        http("PATCH", f"{URL}/rest/v1/highlights?id=eq.{new}", {"deleted": True, "updated_at": later().isoformat()}, user)
        r = talk2(since=since)
        check({"id": new, "book": bid, "gone": True} in r["marks"], "…and so does that it was taken away there")
        phone(None, s2, 4)
        r = talk2(since=since)
        there = next((p for p in r["places"] if p["book"] == bid), {})
        check((there.get("file"), there.get("n"), there.get("by")) == (fl["p"], 5, "phone"), "the phone's place comes, whatever book is open")
        left = {"book": bid, "file": fl["p"], "n": 3, "when": ts(later())}
        r = talk2(since=r["since"], places=[left])
        check(r["done"] == [bid] and [p["n"] for p in r["places"]] == [5] and sql(pos_q)[0]["device"] == "phone-e2e", "read behind it without knowing: refused, and told where the book goes on")
        r = talk2(since=r["since"], places=[{**left, "seen": there["at"]}])
        pos = sql(pos_q)[0]
        check(r["done"] == [bid] and r["places"] == [] and pos["device"].startswith("kobo:") and (pos["section"], pos["sentence"]) == (s2["i"], 2), "«Volver»: he knew, so that place is everyone's")

        print("kobo: finished, then removed on the device")
        report("kobo.5.1", 9, "Finished", later(), fl["p"])
        check(st() == "finished", "Finished on the Kobo → terminado in Atril")
        report("kobo.5.1", 9, "Reading", later(), fl["p"])
        check(st() == "reading", "taken up again on the Kobo (Finished → Reading) → \"Leyendo\"")
        done_q = f"select finished_at from books where id = {lit(bid)}"
        first = sql(done_q)[0]["finished_at"]
        report("kobo.5.1", 9, "Finished", later(), fl["p"])
        check(st() == "finished" and sql(done_q)[0]["finished_at"] == first, "…and put back at once, it keeps the date it was finished")
        report("kobo.5.1", 9, "Reading", later(), fl["p"])
        unread_at = later()  # "no leído" on the Kobo, offline…
        phone(None, s2, 2)   # …then reading on the phone; the Kobo's report arrives after
        report("kobo.1.1", 9, "ReadyToRead", unread_at, cover)
        pos = sql(pos_q)[0]
        check(st() == "reading" and pos["device"] == "phone-e2e" and (pos["section"], pos["sentence"]) == (s2["i"], 2),
              "a «no leído» made on the Kobo before reading done on the phone doesn't take that back")
        http("PATCH", f"{URL}/rest/v1/books?id=eq.{bid}", {"status": "finished", "finished_at": datetime.now(timezone.utc).isoformat(),
             "updated_at": datetime.now(timezone.utc).isoformat()}, user)  # "terminado" on the phone
        report("kobo.6.1", 10, "Reading", later(), fl["p"])
        check(st() == "finished", "\"terminado\" decided on the phone isn't undone by the Kobo reading on")
        since = talk2()["since"]
        r = talk2(since=since, states=[{"book": bid, "state": "reading", "when": ts(later())}])
        check(st() == "reading" and r["done"] == [f"{bid}:state"] and r["states"] == [], "…but «Leyendo» chosen by hand on the Kobo's shelf is everyone's")
        r = talk2(since=since, states=[{"book": bid, "state": "to_read", "when": ts(datetime.now(timezone.utc) - timedelta(hours=1))}])
        check(st() == "reading" and r["states"] == [{"book": bid, "state": "reading"}], "one chosen before that and told later isn't, and the Kobo is told which one is")
        http("PATCH", f"{URL}/rest/v1/books?id=eq.{bid}", {"status": "finished", "finished_at": datetime.now(timezone.utc).isoformat(), "updated_at": later().isoformat()}, user)
        r = talk2(since=since)
        check(r["states"] == [{"book": bid, "state": "finished"}], "\"terminado\" chosen on the phone is told to the Kobo's interface")
        print("kobo: the book is replaced in place (publish_book.py)")
        sync = f"{base}/v1/library/sync"
        has = sql(f"select has_sha, (select sha256 from books where id = {lit(bid)}) sha from kobo_books where book_id = {lit(bid)}")[0]
        check(bool(has["sha"]) and has["has_sha"] == has["sha"], "the download recorded which version the device has")
        _, h, _ = http("GET", sync, headers={**kobo, "x-kobo-synctoken": cursor})
        cursor = h.get("x-kobo-synctoken") or cursor
        sql(f"update books set sha256 = 'replaced-e2e' where id = {lit(bid)}")
        status, h, items = http("GET", sync, headers={**kobo, "x-kobo-synctoken": cursor})
        gone = [i["ChangedEntitlement"]["BookEntitlement"] for i in items if "ChangedEntitlement" in i]
        new = [i["NewEntitlement"] for i in items if "NewEntitlement" in i]
        check(status == 200 and len(gone) == 1 and gone[0]["Id"] == bid and gone[0]["IsRemoved"] is True, "the next sync takes the old version off the device")
        kid = new[0]["BookEntitlement"]["Id"] if new else ""
        check(len(new) == 1 and kid and kid != bid, "…and hands the book as a new one under another id (the device keeps the file of an id it has)")
        check(bool(new) and new[0]["BookMetadata"]["EntitlementId"] == kid and new[0]["ReadingState"]["EntitlementId"] == kid
              and new[0]["BookMetadata"]["DownloadUrls"][0]["Url"].endswith(f"/download/{kid}") and new[0]["BookMetadata"]["Title"],
              "…its metadata, reading state and download all under that id")
        check(new[0]["ReadingState"]["CurrentBookmark"].get("Location", {}).get("Type") == "KoboSpan", "…opening at the place everyone shares")
        cursor = h.get("x-kobo-synctoken") or cursor
        before = sql(pos_q)[0]
        report("kobo.2.1", 11, "Reading", later(), fl["p"])  # the old copy, were it still there
        check(sql(pos_q)[0] == before, "a report from the old version is not taken")
        status, h, items = http("GET", sync, headers={**kobo, "x-kobo-synctoken": cursor})
        new = [i["NewEntitlement"] for i in items if "NewEntitlement" in i]
        check(status == 200 and len(items) == 1 and len(new) == 1 and new[0]["BookEntitlement"]["Id"] == kid, "offered again, same id, until the device downloads it")
        cursor = h.get("x-kobo-synctoken") or cursor
        status, _, meta = http("GET", f"{base}/v1/library/{kid}/metadata", headers=kobo)
        check(status == 200 and meta[0]["EntitlementId"] == kid and meta[0]["DownloadUrls"][0]["Url"].endswith(f"/download/{kid}"), "metadata by the new id")
        status, _, again_ = http("GET", f"{base}/download/{kid}", headers=kobo, raw=True)
        has = sql(f"select has_sha, confirmed_at, kid from kobo_books where book_id = {lit(bid)}")[0]
        check(status == 200 and len(again_) > 0 and has["has_sha"] == "replaced-e2e" and has["confirmed_at"] and has["kid"] == kid, "downloaded: the device has the new version")
        status, _, got = http("GET", f"{base}/v1/library/{kid}/state", headers=kobo)
        check(status == 200 and got[0]["EntitlementId"] == kid, "GET state by the new id")
        at = later()
        status, _, r = http("PUT", f"{base}/v1/library/{kid}/state", {"ReadingStates": [{
            "EntitlementId": kid, "LastModified": ts(at),
            "CurrentBookmark": {"LastModified": ts(at), "ProgressPercent": 50, "ContentSourceProgressPercent": 50,
                                "Location": {"Value": "kobo.2.1", "Type": "KoboSpan", "Source": fl["p"]}},
            "Statistics": {"LastModified": ts(at), "SpentReadingMinutes": 1},
            "StatusInfo": {"LastModified": ts(at), "Status": "Reading", "TimesStartedReading": 1},
        }]}, kobo)
        pos = sql(pos_q)[0]
        check(status == 200 and r["UpdateResults"][0]["EntitlementId"] == kid and pos["device"].startswith("kobo:") and pos["sentence"] == 1,
              "reading on the new version moves the shared place")
        status, h, items = http("GET", sync, headers={**kobo, "x-kobo-synctoken": cursor})
        check(status == 200 and not [i for i in items if "NewEntitlement" in i or "ChangedEntitlement" in i], "…and the book is not sent again")

        status, _, _ = http("DELETE", f"{base}/v1/library/{kid}", headers=kobo)
        removed = sql(f"select removed from kobo_books where book_id = {lit(bid)}")
        check(status == 204 and removed and removed[0]["removed"] is True, "removed on the device: not offered again")

        status, _, _ = http("GET", f"{base}/v1/library/00000000-0000-0000-0000-000000000001/metadata", headers=kobo, raw=True)
        print(f"       a store book's metadata → {status} (redirected to Kobo)")
        log = sql("select method, path, status, note from kobo_log where device_id = (select id from kobo_devices where name = 'e2e' and user_id = " + lit(uid) + ") order by at")
        check(len(log) >= 10 and all("/kobo/" not in r["path"] for r in log), f"{len(log)} requests logged, no token in them")
        for r in log:
            print(f"       {r['status']} {r['method']:6} {r['path'][:60]:60} {r['note'] or ''}")
    finish()


if __name__ == "__main__":
    main()
