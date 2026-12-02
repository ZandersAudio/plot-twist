#include "PianoRollModel.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

namespace
{
int failures = 0;

void check (bool condition, const std::string& message)
{
    std::printf ("  [%s] %s\n", condition ? "PASS" : "FAIL", message.c_str());
    if (! condition)
        ++failures;
}

bool approx (float a, float b, float tolerance) { return std::abs (a - b) <= tolerance; }

void testBands()
{
    std::printf ("bands and LEDs\n");
    using PlotTwist::SurpriseBand;
    check (PlotTwist::bandFor (0.0f) == SurpriseBand::low && PlotTwist::bandFor (0.59f) == SurpriseBand::low, "0-60% is the low band");
    check (PlotTwist::bandFor (0.6f) == SurpriseBand::mid && PlotTwist::bandFor (0.84f) == SurpriseBand::mid, "60-85% is the mid band");
    check (PlotTwist::bandFor (0.85f) == SurpriseBand::high && PlotTwist::bandFor (1.0f) == SurpriseBand::high, "85-100% is the high band");
    check (PlotTwist::ledLevel (0.0f) == 0.0f, "an LED with nothing to show is off");
    check (approx (PlotTwist::ledLevel (0.25f), 0.6f, 1.0e-6f), "LED level is 0.2 + 1.6 x intensity");
    check (PlotTwist::ledLevel (0.9f) == 1.0f, "and is capped at fully lit");
}

void testNotes()
{
    std::printf ("notes\n");
    auto model = std::make_unique<PlotTwist::PianoRollModel>();
    model->noteOn (60, 1.0);
    model->noteOn (67, 1.01);
    model->noteOn (64, 1.02);
    model->melody (60, 1.0, 0.3f);
    model->melody (67, 1.0, 0.7f);
    check (model->numNotes() == 3, "every note is kept");
    check (model->noteAt (0).pitch == 64 && ! model->noteAt (0).melody, "the newest note is first; a lower chord note is not melody");
    check (model->noteAt (1).melody && approx (model->noteAt (1).surprise, 0.7f, 1.0e-6f), "the top note carries the surprise");
    check (! model->noteAt (2).melody, "a replaced melody note is demoted");

    model->noteOff (67, 1.5);
    check (approx ((float) model->noteAt (1).release, 1.5f, 1.0e-6f), "note off ends the matching note");
    model->noteOff (67, 1.6);
    check (approx ((float) model->noteAt (1).release, 1.5f, 1.0e-6f), "a second note off finds nothing open");

    model->noteOn (72, 2.0);
    model->melody (72, 2.0, 0.9f);
    check (model->noteAt (0).melody && model->noteAt (2).melody, "a later onset doesn't touch the earlier group");

    for (int i = 0; i < PlotTwist::PianoRollModel::noteCapacity + 10; ++i)
        model->noteOn (40 + i % 30, 3.0 + i);
    check (model->numNotes() == PlotTwist::PianoRollModel::noteCapacity, "the note ring stops at its capacity");

    model->clear();
    check (model->numNotes() == 0 && model->numCurvePoints() == 0, "clear empties the roll");
}

void testCurve()
{
    std::printf ("curve\n");
    auto model = std::make_unique<PlotTwist::PianoRollModel>();
    for (int i = 0; i < PlotTwist::PianoRollModel::curveCapacity + 5; ++i)
        model->addCurvePoint (i * 0.01, (float) (i % 10) / 10.0f);
    check (model->numCurvePoints() == PlotTwist::PianoRollModel::curveCapacity, "the curve ring stops at its capacity");
    check (approx (model->curveAt (0).value, (float) ((PlotTwist::PianoRollModel::curveCapacity + 4) % 10) / 10.0f, 1.0e-6f),
           "the newest point is first");
}

void testGeometry()
{
    std::printf ("geometry\n");
    auto model = std::make_unique<PlotTwist::PianoRollModel>();
    check (approx (PlotTwist::PianoRollModel::timeToX (10.0, 10.0, 8.0, 0.0f, 400.0f), 400.0f, 1.0e-4f), "now is at the right edge");
    check (approx (PlotTwist::PianoRollModel::timeToX (2.0, 10.0, 8.0, 0.0f, 400.0f), 0.0f, 1.0e-4f), "eight seconds ago is at the left");

    model->noteOn (70, 9.0);
    model->noteOn (74, 9.5);
    model->fitPitchRange (10.0, 8.0, 1.0f);
    check (model->highPitch() - model->lowPitch() >= (float) PlotTwist::PianoRollModel::minimumRange - 1.0e-3f,
           "the range is at least two octaves");
    check (model->lowPitch() < 70.0f && model->highPitch() > 74.0f, "and covers the notes");
    check (approx (model->pitchToY (model->lowPitch(), 0.0f, 100.0f), 100.0f, 1.0e-3f), "the lowest pitch is at the bottom");
    check (approx (model->pitchToY (model->highPitch(), 0.0f, 100.0f), 0.0f, 1.0e-3f), "the highest at the top");
    check (model->rowHeight (240.0f) > 0.0f, "rows have height");

    model->noteOn (30, 9.8);
    model->noteOn (100, 9.9);
    model->fitPitchRange (10.0, 8.0, 0.5f);
    check (model->lowPitch() > 28.0f && model->highPitch() < 102.0f, "smoothing moves part of the way");

    auto empty = std::make_unique<PlotTwist::PianoRollModel>();
    empty->fitPitchRange (100.0, 8.0, 1.0f);
    check (approx (empty->lowPitch(), 48.0f, 1.0e-6f), "an empty roll keeps its range");
}
}

int main()
{
    testBands();
    testNotes();
    testCurve();
    testGeometry();
    std::printf ("\n%s\n", failures == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED");
    return failures == 0 ? 0 : 1;
}
