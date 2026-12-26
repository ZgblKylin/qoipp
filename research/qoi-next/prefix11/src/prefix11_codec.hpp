// prefix11: independent prototype for deferred-commit, single-external-read
// borrowed-row encoding on top of the frozen flags7 / QNC2 plane grammar.
// Variant A replays already-read equal prefix from history.
// Variant B stages only bounded prefix evidence (<=4608 B) and the current
// block's samples. All working buffers are caller-provided; no heap in core.
#pragma once

#include "../../mem10/src/fixed_mem_codec.hpp"

#include <cstring>
#include <cstdint>
#include <cstddef>
#include <string>

namespace prefix11 {

using mem10::CodecError;
using mem10::ByteSink;
using mem10::BitWriter;
using mem10::Crc32;
using mem10::GhPlan;

constexpr size_t kHistoryBytes = 65536u;
constexpr size_t kPrefixStageCapBytes = 4608u; // theoretical 4096 * 9 bit
constexpr size_t kPrefixStageBytes = 4608u;

enum class Profile : uint8_t { Yuv9Flags7 = 0, Yuva10Flags7 = 1, Qnc2Base = 2, Qnc2RowRun = 3, Qnc2Gap8 = 4 };

inline bool isRowRunProfile(Profile p) { return p == Profile::Qnc2RowRun || p == Profile::Qnc2Gap8; }
inline bool isQnc2Profile(Profile p) { return p != Profile::Yuv9Flags7 && p != Profile::Yuva10Flags7; }
inline const char* profileName(Profile p) {
    switch (p) {
    case Profile::Yuv9Flags7: return "YUV9_FLAGS7";
    case Profile::Yuva10Flags7: return "YUVA10_FLAGS7";
    case Profile::Qnc2Base: return "QNC2_0x05";
    case Profile::Qnc2RowRun: return "QNC2_0x0D";
    default: return "QNC2_0x15";
    }
}

struct Stats {
    uint64_t rows = 0, codedRows = 0, copiedRows = 0;
    uint64_t constRows = 0, repeatRunRows = 0;
    uint64_t constRunTokens = 0, repeatRunTokens = 0;
    uint64_t rowFlagBits = 0; // baseline COPY_ROW bits or ROW RUN 0-prefix bits
    // Every current-row sample read from the caller's row pointer. Strict: == raw bytes.
    uint64_t externalReads = 0;
    // Internal history-buffer loads, separated by purpose.
    uint64_t histCompareLoads = 0;   // equality scan
    uint64_t histReplayLoads = 0;    // variant A: re-encode already-read equal prefix
    uint64_t histAboveLoads = 0;     // UP residuals / speculative constant block
    uint64_t histStores = 0;
    // Bounded prefix-stage accounting (variant B).
    uint64_t stageBitsPeak = 0;
    uint64_t stageBytesPeak = 0;     // ceil(stageBitsPeak/8)
    uint64_t groupBytesPeak = 0;     // live prior samples of current block (<=16)
    uint64_t heldSamplePeak = 0;     // 0/1: the first-difference sample held outside row
    uint64_t stageDataPeak = 0;      // stageBytes + live group + heldSample, simultaneous
    uint64_t stageCapacity = 0;
    uint64_t payloadBits = 0;
    uint64_t histLoadsTotal() const { return histCompareLoads + histReplayLoads + histAboveLoads; }
};

struct Workspace {
    uint8_t* history = nullptr;
    size_t historyCap = 0;
    uint8_t* prefixStage = nullptr; // required only for staged=true
    size_t prefixStageCap = 0;
    uint8_t* outBuf = nullptr;      // optional output-bit staging (separate from prefix stage)
    size_t outBufCap = 0;
};

template <class W>
inline void putGamma(W& w, uint32_t n) {
    uint32_t t = n;
    int k = 0;
    while (t > 1u) { t >>= 1; ++k; }
    w.putZero(k);
    for (int i = k; i >= 0; --i) w.put((n >> i) & 1u, 1);
}

template <class W>
inline void flushZeroRun(W& w, uint64_t& pendingRun) {
    while (pendingRun > 0) {
        if (pendingRun >= 256) { w.put(15, 4); w.put(0, 1); w.put(255, 8); pendingRun -= 256; }
        else if (pendingRun >= 4) { w.put(15, 4); w.put(0, 1); w.put((uint32_t)(pendingRun - 1), 8); pendingRun = 0; }
        else { while (pendingRun > 0) { w.put(0, 4); --pendingRun; } }
    }
}

// ---- optional gap8 sparse candidate (QNC2 0x15 only) ------------------------
// Taken strictly shorter than the cheapest legacy candidate; ties keep legacy.
// Header = outer tag15 + ext1 + inner tag15 + predictor bit (10 bits total).
inline uint32_t gammaBits(uint32_t n) {
    uint32_t k = 0, t = n;
    while (t > 1u) { t >>= 1; ++k; }
    return 2u * k + 1u;
}
inline uint64_t gap8BodyBits(const uint8_t* u, int n) {
    uint64_t bits = 0; uint32_t gap = 0;
    for (int i = 0; i < n; ++i) {
        if (u[i] != 0u) { bits += gammaBits(gap + 1u); bits += 8u; gap = 0; } else ++gap;
    }
    if (gap > 0u) bits += gammaBits(gap + 1u);
    return bits;
}
template <class W>
inline void gap8Write(W& w, const uint8_t* u, int n) {
    uint32_t gap = 0;
    for (int i = 0; i < n; ++i) {
        if (u[i] != 0u) {
            putGamma(w, gap + 1u);
            w.put((uint32_t)u[i], 8);
            gap = 0;
        } else ++gap;
    }
    if (gap > 0u) putGamma(w, gap + 1u);
}
template <class W>
inline void writeBlockArrays(W& w, const uint8_t* ul, const uint8_t* uu, int n,
                             bool yPos, bool gap8) {
    const GhPlan lm = mem10::analyzeGh(ul, n);
    bool legacyUp = false; GhPlan um;
    if (yPos) { um = mem10::analyzeGh(uu, n); legacyUp = (um.totalBits + 5 < lm.totalBits); }
    const uint64_t legacyCost = legacyUp ? (uint64_t)(um.totalBits + 5) : (uint64_t)lm.totalBits;
    if (gap8) {
        const uint64_t leftGap = 10u + gap8BodyBits(ul, n);
        const uint64_t upGap = yPos ? (10u + gap8BodyBits(uu, n)) : (uint64_t)~0ull;
        if (leftGap < legacyCost || upGap < legacyCost) {
            w.put(15, 4); w.put(1, 1); w.put(15, 4);
            if (leftGap <= upGap) { w.put(0, 1); gap8Write(w, ul, n); }
            else { w.put(1, 1); gap8Write(w, uu, n); }
            return;
        }
    }
    if (legacyUp) { w.put(15, 4); w.put(1, 1); mem10::writeGh(w, uu, n, um); }
    else mem10::writeGh(w, ul, n, lm);
}

// Encode one full non-zero-LEFT block from arrays, used for the staged
// speculative constant block 0. Same choice rule as the normal block loop.
template <class W>
inline void encodeFullBlockArrays(W& w, const uint8_t* ul, const uint8_t* uu, int ml,
                                  bool yPos, bool gap8, uint64_t& pendingRun) {
    if (ml == 0) { ++pendingRun; return; }
    if (pendingRun) flushZeroRun(w, pendingRun);
    writeBlockArrays(w, ul, uu, 16, yPos, gap8);
}

// Encode full blocks [startBlock..full) and the short tail from an Access.
// Access provides sample(i) (current row, at most once externally) and
// above(i,s) (old above row, then history update). This reproduces mem10's
// block decision and pending zero-RUN state bit-for-bit; with gap8=true it
// reproduces yuva11's QNC2 0x15 choices.
template <class Access, class W>
inline void encodeBlocksFrom(Access& ra, uint32_t pw, bool yPos, uint32_t startBlock,
                             int prev, uint64_t pendingRun, W& w, bool gap8) {
    const uint32_t full = pw / 16u;
    for (uint32_t bi = startBlock; bi < full; ++bi) {
        const uint32_t x = bi * 16u;
        uint8_t ul[16] = {}, uu[16] = {};
        int ml = 0;
        for (uint32_t j = 0; j < 16u; ++j) {
            const uint32_t i = x + j;
            const uint8_t s = ra.sample(i);
            const uint8_t a = ra.above(i, s);
            const int vl = mem10::zigzagRaw((int)s - prev);
            prev = (int)s;
            ul[j] = (uint8_t)vl; ml |= vl;
            if (yPos) uu[j] = (uint8_t)mem10::zigzagRaw((int)s - (int)a);
        }
        if (ml == 0) { ++pendingRun; continue; }
        if (pendingRun) flushZeroRun(w, pendingRun);
        writeBlockArrays(w, ul, uu, 16, yPos, gap8);
    }
    const uint32_t x = full * 16u;
    const uint32_t n = pw - x;
    if (n > 0u) {
        uint8_t ul[16] = {}, uu[16] = {};
        for (uint32_t j = 0; j < n; ++j) {
            const uint32_t i = x + j;
            const uint8_t s = ra.sample(i);
            const uint8_t a = ra.above(i, s);
            const int vl = mem10::zigzagRaw((int)s - prev);
            prev = (int)s;
            ul[j] = (uint8_t)vl;
            if (yPos) uu[j] = (uint8_t)mem10::zigzagRaw((int)s - (int)a);
        }
        if (pendingRun) flushZeroRun(w, pendingRun);
        writeBlockArrays(w, ul, uu, (int)n, yPos, gap8);
    }
    if (pendingRun) flushZeroRun(w, pendingRun);
}

// ---- container cores -------------------------------------------------------
inline void appendUleb(uint8_t* dst, uint32_t& n, uint32_t v) {
    do {
        uint8_t b = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        if (v) b |= 0x80u;
        dst[n++] = b;
    } while (v != 0u);
}

class Qnc2Core {
public:
    void begin(uint8_t flags, uint32_t w, uint32_t h, ByteSink& sink, uint8_t* outBuf, size_t outCap) {
        sink_ = &sink;
        uint8_t hdr[16] = {};
        uint32_t n = 0;
        hdr[n++] = 'Q'; hdr[n++] = 'N'; hdr[n++] = 'C'; hdr[n++] = '2';
        hdr[n++] = flags;
        appendUleb(hdr, n, w); appendUleb(hdr, n, h);
        crc_ = Crc32();
        crc_.update(hdr, n);
        sink.write(hdr, n);
        bw_.begin(sink, outBuf, outCap, &crc_);
        begun_ = true; finished_ = false;
    }
    BitWriter& writer() { return bw_; }
    uint64_t finish() {
        if (!begun_ || finished_) throw CodecError("bad_finish");
        bw_.finish();
        const uint64_t bits = bw_.bits();
        uint8_t tail[4];
        mem10::wr32(tail, crc_.digest());
        sink_->write(tail, 4);
        finished_ = true;
        return bits;
    }
private:
    ByteSink* sink_ = nullptr;
    Crc32 crc_;
    BitWriter bw_;
    bool begun_ = false, finished_ = false;
};

class ContainerCore {
public:
    void begin(Profile p, uint32_t w, uint32_t h, ByteSink& sink, uint8_t* outBuf, size_t outCap) {
        profile_ = p;
        if (p == Profile::Yuv9Flags7) flag7_.begin(mem10::Container::YUV9, w, h, 7, sink, outBuf, outCap);
        else if (p == Profile::Yuva10Flags7) flag7_.begin(mem10::Container::YUVA10, w, h, 7, sink, outBuf, outCap);
        else qnc_.begin(p == Profile::Qnc2Base ? 0x05u : (p == Profile::Qnc2RowRun ? 0x0Du : 0x15u), w, h, sink, outBuf, outCap);
    }
    BitWriter& writer() {
        return (profile_ == Profile::Yuv9Flags7 || profile_ == Profile::Yuva10Flags7) ? flag7_.writer() : qnc_.writer();
    }
    uint64_t finish() {
        if (profile_ == Profile::Yuv9Flags7 || profile_ == Profile::Yuva10Flags7) {
            mem10::EncodeStats st;
            flag7_.finish(st);
            return st.payloadBits;
        }
        return qnc_.finish();
    }
private:
    Profile profile_ = Profile::Yuv9Flags7;
    mem10::StreamEncoderCore flag7_;
    Qnc2Core qnc_;
};

// ---- access policies -------------------------------------------------------
struct NormalAccess {
    const uint8_t* row; uint8_t* hist; bool yPos; Stats* st;
    inline uint8_t sample(uint32_t i) { ++st->externalReads; return row[i]; }
    inline uint8_t above(uint32_t i, uint8_t s) {
        uint8_t a = 0;
        if (yPos) { ++st->histAboveLoads; a = hist[i]; }
        hist[i] = s; ++st->histStores;
        return a;
    }
};

// Variant A, baseline COPY_ROW: p is the first difference. i<p is replayed
// from history (one load supplies both current and above); i==p uses the
// already-read sample and saved above byte; i>p reads the caller once.
struct CopyHistAccess {
    const uint8_t* row; uint8_t* hist; Stats* st; uint32_t p; uint8_t sDiff; uint8_t aDiff;
    inline uint8_t sample(uint32_t i) {
        if (i < p) { ++st->histReplayLoads; return hist[i]; }
        if (i == p) return sDiff;
        ++st->externalReads; return row[i];
    }
    inline uint8_t above(uint32_t i, uint8_t s) {
        if (i < p) return s; // old history equals current here
        if (i == p) { hist[i] = s; ++st->histStores; return aDiff; }
        ++st->histAboveLoads; const uint8_t a = hist[i]; hist[i] = s; ++st->histStores; return a;
    }
};

// Variant A, ROW RUN coded row: first difference from history at pSame, first
// non-constant sample at pConst, q=max(pSame,pConst) is the second exclusion.
// For i<q: i<pSame equals history; otherwise the constant first value cv.
struct RowRunHistAccess {
    const uint8_t* row; uint8_t* hist; bool yPos; Stats* st;
    uint32_t pSame, q; uint8_t cv, sDiff;
    inline uint8_t sample(uint32_t i) {
        if (i < q) {
            if (i < pSame) { ++st->histReplayLoads; return hist[i]; }
            return cv;
        }
        if (i == q) return sDiff;
        ++st->externalReads; return row[i];
    }
    inline uint8_t above(uint32_t i, uint8_t s) {
        if (i < q && i < pSame) return s; // equal history
        uint8_t a = 0;
        if (yPos) { ++st->histAboveLoads; a = hist[i]; }
        hist[i] = s; ++st->histStores;
        return a;
    }
};

// Variant B, after commit inside the block starting at startX with r prior
// samples held in group[0..r). q=startX+r. For i<q, history equals current only
// while i<pSame; otherwise the old above is loaded. From q on normal single read.
struct StageAccess {
    const uint8_t* row; uint8_t* hist; bool yPos; Stats* st;
    uint32_t pSame, q, startX, r;
    const uint8_t* group;
    uint8_t sDiff;
    inline uint8_t sample(uint32_t i) {
        if (i < startX + r) return group[i - startX];
        if (i == startX + r) return sDiff;
        ++st->externalReads; return row[i];
    }
    inline uint8_t above(uint32_t i, uint8_t s) {
        if (i < startX + r && i < pSame) return s; // old history == current
        uint8_t a = 0;
        if (yPos) { ++st->histAboveLoads; a = hist[i]; }
        hist[i] = s; ++st->histStores;
        return a;
    }
};

// ---- deferred row encoder ---------------------------------------------------
class DeferredRowEncoder {
public:
    DeferredRowEncoder() = default;
    DeferredRowEncoder(const DeferredRowEncoder&) = delete;
    DeferredRowEncoder& operator=(const DeferredRowEncoder&) = delete;

    void begin(Profile profile, uint32_t w, uint32_t h, ByteSink& sink,
               const Workspace& ws, bool staged) {
        if (w == 0 || h == 0 || w > mem10::kMaxWidth) throw CodecError("dimension_limit");
        if (!ws.history || ws.historyCap < (size_t)w) throw CodecError("history_capacity");
        if (staged && (!ws.prefixStage || ws.prefixStageCap < kPrefixStageCapBytes))
            throw CodecError("prefix_stage_capacity");
        if (ws.outBufCap && !ws.outBuf) throw CodecError("bad_out_stage");
        profile_ = profile; rowRun_ = isRowRunProfile(profile); gap8_ = (profile == Profile::Qnc2Gap8); staged_ = staged;
        w_ = w; h_ = h; cw_ = (w + 1u) / 2u; ch_ = (h + 1u) / 2u;
        planes_ = (profile == Profile::Yuv9Flags7) ? 3 : 4;
        pw_ = w; ph_ = h; plane_ = 0; y_ = 0;
        hist_ = ws.history; histCap_ = ws.historyCap;
        stageBuf_ = ws.prefixStage; stageCap_ = ws.prefixStageCap;
        rowsExpected_ = (uint64_t)h + 2ull * (uint64_t)ch_ + (planes_ == 4 ? (uint64_t)h : 0ull);
        st_ = Stats();
        st_.stageCapacity = staged_ ? (uint64_t)stageCap_ : 0ull;
        pKind_ = NONE; pVal_ = 0; pCount_ = 0;
        out_.begin(profile, w, h, sink, ws.outBuf, ws.outBufCap);
        started_ = true; finished_ = false;
    }

    void push_row(const uint8_t* row, size_t len) {
        if (!started_ || finished_) throw CodecError("not_started_or_finished");
        if (plane_ >= planes_) throw CodecError("too_many_rows");
        if (!row) throw CodecError("bad_row");
        if (len != (size_t)pw_) throw CodecError("invalid_row_length");
        const bool yPos = y_ > 0;
        if (rowRun_) {
            if (staged_) pushRowRunStage(row, pw_, yPos); else pushRowRunHist(row, pw_, yPos);
        } else {
            if (staged_) pushCopyStage(row, pw_, yPos); else pushCopyHist(row, pw_, yPos);
        }
        advanceRow();
    }

    void finish() {
        if (!started_ || finished_) throw CodecError("not_started_or_finished");
        if (plane_ != planes_ || st_.rows != rowsExpected_) throw CodecError("incomplete_stream");
        const uint64_t bits = out_.finish();
        st_.payloadBits = bits;
        finished_ = true;
    }
    const Stats& stats() const { return st_; }
    bool finished() const { return finished_; }
    bool staged() const { return staged_; }
    Profile profile() const { return profile_; }

private:
    enum RunKind : uint8_t { NONE = 0, CONST = 1, REPEAT = 2 };
    void flushRowRun(BitWriter& w) {
        if (pKind_ == CONST) {
            w.put(1, 1); w.put(1, 1); w.put((uint32_t)pVal_, 8); putGamma(w, pCount_);
            ++st_.constRunTokens;
        } else if (pKind_ == REPEAT) {
            w.put(1, 1); w.put(0, 1); putGamma(w, pCount_);
            ++st_.repeatRunTokens;
        }
        pKind_ = NONE; pCount_ = 0;
    }
    void handleConst(uint8_t cv, bool same, uint32_t pw) {
        if (pKind_ == CONST && pVal_ == cv) {
            ++pCount_;
        } else {
            BitWriter& w = out_.writer();
            flushRowRun(w);
            pKind_ = CONST; pVal_ = cv; pCount_ = 1;
        }
        if (!same) { std::memset(hist_, cv, pw); st_.histStores += pw; }
        ++st_.constRows;
    }
    void handleRepeat() {
        if (pKind_ == REPEAT) ++pCount_;
        else {
            BitWriter& w = out_.writer();
            flushRowRun(w);
            pKind_ = REPEAT; pCount_ = 1;
        }
        ++st_.repeatRunRows;
    }
    void advanceRow() {
        ++st_.rows; ++y_;
        if (y_ == ph_) {
            if (rowRun_) { BitWriter& w = out_.writer(); flushRowRun(w); }
            ++plane_; y_ = 0;
            if (plane_ < planes_) {
                pw_ = (plane_ == 1 || plane_ == 2) ? cw_ : w_;
                ph_ = (plane_ == 1 || plane_ == 2) ? ch_ : h_;
            }
        }
    }
    void noteStage(uint32_t groupLive, bool held) {
        const uint64_t bits = stage_.bits();
        const uint64_t sb = (bits + 7u) / 8u;
        if (bits > st_.stageBitsPeak) st_.stageBitsPeak = bits;
        if (sb > st_.stageBytesPeak) st_.stageBytesPeak = sb;
        if ((uint64_t)groupLive > st_.groupBytesPeak) st_.groupBytesPeak = (uint64_t)groupLive;
        if (held && st_.heldSamplePeak < 1) st_.heldSamplePeak = 1;
        const uint64_t comb = sb + (uint64_t)groupLive + (held ? 1u : 0u);
        if (comb > st_.stageDataPeak) st_.stageDataPeak = comb;
    }
    void checkStage() {
        if (stage_.overflow()) throw CodecError("prefix_stage_overflow");
    }

    // ---- variant A: baseline COPY_ROW, history replay ----
    void pushCopyHist(const uint8_t* row, uint32_t pw, bool yPos) {
        BitWriter& w = out_.writer();
        if (!yPos) {
            NormalAccess ra{row, hist_, false, &st_};
            encodeBlocksFrom(ra, pw, false, 0, 0, 0, w, gap8_);
            ++st_.codedRows;
            return;
        }
        uint32_t p = 0; uint8_t sDiff = 0, aDiff = 0;
        for (; p < pw; ++p) {
            const uint8_t s = row[p]; ++st_.externalReads;
            const uint8_t h = hist_[p]; ++st_.histCompareLoads;
            if (s != h) { sDiff = s; aDiff = h; break; }
        }
        if (p == pw) {
            w.put(1, 1); ++st_.rowFlagBits; ++st_.copiedRows;
            return;
        }
        w.put(0, 1); ++st_.rowFlagBits;
        CopyHistAccess ra{row, hist_, &st_, p, sDiff, aDiff};
        encodeBlocksFrom(ra, pw, true, 0, 0, 0, w, gap8_);
        ++st_.codedRows;
    }

    // ---- variant B: baseline COPY_ROW, bounded prefix stage ----
    void pushCopyStage(const uint8_t* row, uint32_t pw, bool yPos) {
        BitWriter& w = out_.writer();
        if (!yPos) {
            NormalAccess ra{row, hist_, false, &st_};
            encodeBlocksFrom(ra, pw, false, 0, 0, 0, w, gap8_);
            ++st_.codedRows;
            return;
        }
        stage_.begin(stageBuf_, stageCap_);
        uint64_t pendingRun = 0; int prev = 0;
        const uint32_t full = pw / 16u, tail = pw % 16u;
        for (uint32_t b = 0; b < full; ++b) {
            const uint32_t x = b * 16u;
            bool lz = true; int last = prev;
            uint32_t r = 0; bool diff = false; uint8_t sDiff = 0;
            for (; r < 16u; ++r) {
                const uint8_t s = row[x + r]; ++st_.externalReads;
                const uint8_t h = hist_[x + r]; ++st_.histCompareLoads;
                if (s != h) { diff = true; sDiff = s; break; }
                if (s != (uint8_t)last) lz = false;
                last = s;
                group_[r] = s;
                noteStage(r + 1u, false);
            }
            if (diff) {
                noteStage(r, true);
                w.put(0, 1); ++st_.rowFlagBits;
                checkStage();
                if (stage_.bits() > 0) stage_.flushTo(w);
                StageAccess ra{row, hist_, true, &st_, x + r, x + r, x, r, group_, sDiff};
                encodeBlocksFrom(ra, pw, true, b, prev, pendingRun, w, gap8_);
                stage_.reset(); ++st_.codedRows;
                return;
            }
            if (b == full - 1u && tail == 0u) {
                // Final full block of the row: if it stays equal the row is
                // COPY_ROW and its staged bits would be discarded; skip stage.
                prev = last;
                continue;
            }
            if (lz) ++pendingRun;
            else {
                if (pendingRun) flushZeroRun(stage_, pendingRun);
                stage_.put(15, 4); stage_.put(1, 1); stage_.put(0, 4); // UP + zero GH = 9 bits
                checkStage();
            }
            prev = last;
            noteStage(0, false);
        }
        if (tail > 0u) {
            const uint32_t x = full * 16u;
            uint32_t r = 0; bool diff = false; uint8_t sDiff = 0;
            for (; r < tail; ++r) {
                const uint8_t s = row[x + r]; ++st_.externalReads;
                const uint8_t h = hist_[x + r]; ++st_.histCompareLoads;
                if (s != h) { diff = true; sDiff = s; break; }
                group_[r] = s;
                noteStage(r + 1u, false);
            }
            if (diff) {
                noteStage(r, true);
                w.put(0, 1); ++st_.rowFlagBits;
                checkStage();
                if (stage_.bits() > 0) stage_.flushTo(w);
                StageAccess ra{row, hist_, true, &st_, x + r, x + r, x, r, group_, sDiff};
                encodeBlocksFrom(ra, pw, true, full, prev, pendingRun, w, gap8_);
                stage_.reset(); ++st_.codedRows;
                return;
            }
        }
        // every block and the tail equal history
        w.put(1, 1); ++st_.rowFlagBits; ++st_.copiedRows;
        stage_.reset();
    }

    // ---- variant A: ROW RUN, history replay ----
    void pushRowRunHist(const uint8_t* row, uint32_t pw, bool yPos) {
        BitWriter& w = out_.writer();
        bool isConst = true, same = yPos;
        uint8_t cv = 0;
        uint32_t pSame = yPos ? pw : 0u, pConst = pw;
        for (uint32_t i = 0; i < pw; ++i) {
            const uint8_t s = row[i]; ++st_.externalReads;
            if (i == 0u) cv = s;
            if (isConst && s != cv) { isConst = false; pConst = i; }
            if (same) {
                const uint8_t h = hist_[i]; ++st_.histCompareLoads;
                if (s != h) { same = false; pSame = i; }
            }
            if (!isConst && !same) {
                flushRowRun(w);
                w.put(0, 1); ++st_.rowFlagBits;
                RowRunHistAccess ra{row, hist_, yPos, &st_, pSame, i, cv, s};
                encodeBlocksFrom(ra, pw, yPos, 0, 0, 0, w, gap8_);
                ++st_.codedRows;
                (void)pConst;
                return;
            }
        }
        if (isConst) handleConst(cv, same, pw);
        else if (same) handleRepeat();
        else throw CodecError("internal_rowrun_state");
    }

    // ---- variant B: ROW RUN, bounded prefix stage ----
    void pushRowRunStage(const uint8_t* row, uint32_t pw, bool yPos) {
        BitWriter& w = out_.writer();
        stage_.begin(stageBuf_, stageCap_);
        uint64_t pendingRun = 0; int prev = 0;
        bool isConst = true, same = yPos;
        uint8_t cv = 0;
        uint32_t pSame = yPos ? pw : 0u, pConst = pw;
        const uint32_t full = pw / 16u, tail = pw % 16u;

        for (uint32_t b = 0; b < full; ++b) {
            const uint32_t x = b * 16u;
            bool lz = true; int last = prev;
            for (uint32_t r = 0; r < 16u; ++r) {
                const uint32_t i = x + r;
                const uint8_t s = row[i]; ++st_.externalReads;
                if (i == 0u) cv = s;
                if (isConst && s != cv) { isConst = false; pConst = i; }
                if (same) {
                    const uint8_t h = hist_[i]; ++st_.histCompareLoads;
                    if (s != h) { same = false; pSame = i; }
                }
                if (!isConst && !same) {
                    noteStage(r, true);
                    flushRowRun(w);
                    w.put(0, 1); ++st_.rowFlagBits;
                    checkStage();
                    for (uint32_t j = pSame; j < x; ++j) { hist_[j] = cv; ++st_.histStores; }
                    if (stage_.bits() > 0) stage_.flushTo(w);
                    StageAccess ra{row, hist_, yPos, &st_, pSame, i, x, r, group_, s};
                    encodeBlocksFrom(ra, pw, yPos, b, prev, pendingRun, w, gap8_);
                    stage_.reset(); ++st_.codedRows;
                    (void)pConst;
                    return;
                }
                if (s != (uint8_t)last) lz = false;
                last = s;
                group_[r] = s;
                noteStage(r + 1u, false);
            }
            const bool lastBlockOfRow = (x + 16u == pw);
            if (same) {
                if (!lastBlockOfRow) {
                    if (lz) ++pendingRun;
                    else {
                        if (pendingRun) flushZeroRun(stage_, pendingRun);
                        stage_.put(15, 4); stage_.put(1, 1); stage_.put(0, 4);
                        checkStage();
                    }
                    noteStage(0, false);
                }
                prev = last;
            } else if (isConst) {
                // row so far is constant cv but differs from history: stage the
                // body a coded row would have, in case a later sample breaks it.
                if (!lastBlockOfRow) {
                    if (x == 0u) {
                        uint8_t ul[16] = {}, uu[16] = {};
                        ul[0] = (uint8_t)mem10::zigzagRaw((int)cv);
                        if (yPos) {
                            for (uint32_t j = 0; j < 16u; ++j) {
                                const uint8_t h = hist_[j]; ++st_.histAboveLoads;
                                uu[j] = (uint8_t)mem10::zigzagRaw((int)cv - (int)h);
                            }
                        }
                        encodeFullBlockArrays(stage_, ul, uu, (int)ul[0], yPos, gap8_, pendingRun);
                        checkStage();
                    } else {
                        // all 16 samples are cv and prev==cv => LEFT all zero
                        ++pendingRun;
                    }
                    noteStage(0, false);
                }
                prev = last;
            } else {
                throw CodecError("internal_rowrun_state");
            }
        }

        if (tail > 0u) {
            const uint32_t x = full * 16u;
            for (uint32_t r = 0; r < tail; ++r) {
                const uint32_t i = x + r;
                const uint8_t s = row[i]; ++st_.externalReads;
                if (i == 0u) cv = s;
                if (isConst && s != cv) { isConst = false; pConst = i; }
                if (same) {
                    const uint8_t h = hist_[i]; ++st_.histCompareLoads;
                    if (s != h) { same = false; pSame = i; }
                }
                if (!isConst && !same) {
                    noteStage(r, true);
                    flushRowRun(w);
                    w.put(0, 1); ++st_.rowFlagBits;
                    checkStage();
                    for (uint32_t j = pSame; j < x; ++j) { hist_[j] = cv; ++st_.histStores; }
                    if (stage_.bits() > 0) stage_.flushTo(w);
                    StageAccess ra{row, hist_, yPos, &st_, pSame, i, x, r, group_, s};
                    encodeBlocksFrom(ra, pw, yPos, full, prev, pendingRun, w, gap8_);
                    stage_.reset(); ++st_.codedRows;
                    (void)pConst;
                    return;
                }
                group_[r] = s;
                noteStage(r + 1u, false);
            }
        }
        // Row ends still undecided: discard speculative coded-body bits.
        stage_.reset();
        if (isConst) handleConst(cv, same, pw);
        else if (same) handleRepeat();
        else throw CodecError("internal_rowrun_state");
        (void)pConst;
    }

    ContainerCore out_;
    Profile profile_ = Profile::Yuv9Flags7;
    bool rowRun_ = false, gap8_ = false, staged_ = false, started_ = false, finished_ = false;
    uint32_t w_ = 0, h_ = 0, cw_ = 0, ch_ = 0, pw_ = 0, ph_ = 0;
    int plane_ = 0; uint32_t y_ = 0;
    int planes_ = 3;
    uint64_t rowsExpected_ = 0;
    uint8_t* hist_ = nullptr; size_t histCap_ = 0;
    uint8_t* stageBuf_ = nullptr; size_t stageCap_ = 0;
    uint8_t group_[16] = {};
    mem10::RowStage stage_;
    RunKind pKind_ = NONE; uint8_t pVal_ = 0; uint32_t pCount_ = 0;
    Stats st_;
};

} // namespace prefix11
