#include "PluginEditor.h"

#include <array>
#include <cmath>

//==============================================================================
// Palette, fonts, small helpers (everything here is internal to the editor)
//==============================================================================
namespace
{
    using namespace juce;

    namespace col
    {
        const Colour bg        { 0xff0b0e13 };
        const Colour panel     { 0xff131820 };
        const Colour panelHi   { 0xff1b222c };
        const Colour stroke    { 0xff28323f };
        const Colour track     { 0xff232c38 };
        const Colour text      { 0xffe9eef4 };
        const Colour dim       { 0xff7c8999 };
        const Colour accent    { 0xff38e0b3 };
        const Colour amber     { 0xffffb454 };
    }

    const char* const kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    bool isBlackKey (int midi)
    {
        switch (((midi % 12) + 12) % 12)
        {
            case 1: case 3: case 6: case 8: case 10: return true;
            default: return false;
        }
    }

    String noteName (int midi)
    {
        const int pc = ((midi % 12) + 12) % 12;
        const int oct = (int) std::floor ((double) midi / 12.0) - 1;
        return String (kNoteNames[pc]) + String (oct);
    }

    Font uiFont (float size, bool bold = false)
    {
        return Font (FontOptions (size, bold ? Font::bold : Font::plain));
    }

    //==========================================================================
    /** Dark custom LookAndFeel: rotary knobs, bypass pill, combo boxes. */
    class VoxLookAndFeel : public LookAndFeel_V4
    {
    public:
        VoxLookAndFeel()
        {
            setColour (PopupMenu::backgroundColourId,            col::panelHi);
            setColour (PopupMenu::textColourId,                  col::text);
            setColour (PopupMenu::highlightedBackgroundColourId, col::accent);
            setColour (PopupMenu::highlightedTextColourId,       col::bg);
            setColour (PopupMenu::headerTextColourId,            col::dim);

            setColour (ComboBox::backgroundColourId,     col::panelHi);
            setColour (ComboBox::textColourId,           col::text);
            setColour (ComboBox::outlineColourId,        col::stroke);
            setColour (ComboBox::arrowColourId,          col::dim);
            setColour (ComboBox::focusedOutlineColourId, col::accent);

            setColour (Label::textColourId, col::text);
            setColour (Slider::rotarySliderFillColourId,    col::accent);
            setColour (Slider::rotarySliderOutlineColourId, col::track);
        }

        Font getComboBoxFont (ComboBox&) override     { return uiFont (12.0f); }
        Font getPopupMenuFont() override              { return uiFont (12.5f); }

        void drawRotarySlider (Graphics& g, int x, int y, int width, int height, float pos,
                               float startAngle, float endAngle, Slider&) override
        {
            const auto area = Rectangle<int> (x, y, width, height).toFloat();
            const float radius = jmin (area.getWidth(), area.getHeight()) * 0.5f;
            const Point<float> centre (area.getCentreX(), area.getCentreY());

            const float arcR  = radius - 3.0f;
            const float angle = startAngle + pos * (endAngle - startAngle);
            const PathStrokeType thick (5.0f, PathStrokeType::curved, PathStrokeType::rounded);

            Path bgArc;
            bgArc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
            g.setColour (col::track);
            g.strokePath (bgArc, thick);

            if (angle - startAngle > 0.002f)
            {
                Path val;
                val.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
                g.setColour (col::accent);
                g.strokePath (val, thick);
            }

            const float bodyR = jmax (4.0f, arcR - 10.0f);
            g.setColour (col::panelHi);
            g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
            g.setColour (col::stroke);
            g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.2f);

            Path pointer;
            pointer.addRoundedRectangle (-1.5f, -bodyR + 3.0f, 3.0f, bodyR * 0.55f, 1.5f);
            pointer.applyTransform (AffineTransform::rotation (angle).translated (centre.x, centre.y));
            g.setColour (col::text);
            g.fillPath (pointer);
        }

        void drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool down) override
        {
            const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool on = b.getToggleState();

            g.setColour (on ? col::accent
                            : (highlighted || down ? col::panelHi.brighter (0.18f) : col::panelHi));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (on ? col::accent : col::stroke);
            g.drawRoundedRectangle (r, 7.0f, 1.0f);

            g.setColour (on ? col::bg : col::text);
            g.setFont (uiFont (11.0f, true));
            g.drawText (b.getButtonText(), b.getLocalBounds(), Justification::centred, false);
        }
    };

    //==========================================================================
    /** Rotary knob with a caption above and a value readout below. */
    class Knob : public Component
    {
    public:
        explicit Knob (const String& caption)
            : title (caption)
        {
            addAndMakeVisible (slider);
            slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            slider.setRotaryParameters (MathConstants<float>::pi * 1.25f,
                                        MathConstants<float>::pi * 2.75f, true);
            slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
            slider.setWantsKeyboardFocus (false);
        }

        void setValueText (const String& t)
        {
            if (valueText != t) { valueText = t; repaint(); }
        }

        void paint (Graphics& g) override
        {
            auto r = getLocalBounds();
            g.setColour (col::dim);
            g.setFont (uiFont (9.5f, true));
            g.drawText (title, r.removeFromTop (16), Justification::centred, false);
            g.setColour (col::text);
            g.setFont (uiFont (11.5f));
            g.drawText (valueText, r.removeFromBottom (17), Justification::centred, false);
        }

        void resized() override
        {
            slider.setBounds (getLocalBounds().withTrimmedTop (15).withTrimmedBottom (17).reduced (4, 0));
        }

        Slider slider;

    private:
        String title, valueText;
    };

    //==========================================================================
    /** Tuner arc: input deviation (amber ring) and corrected pitch (mint dot). */
    class PitchArc : public Component
    {
    public:
        void setState (bool v, float hzIn, float inCentsIn, float outCentsIn, float outMidiIn)
        {
            if (v == voiced
                 && std::abs (inCentsIn - inCents) < 0.2f
                 && std::abs (outCentsIn - outCents) < 0.2f
                 && std::abs (outMidiIn - outMidi) < 0.005f
                 && std::abs (hzIn - hz) < 0.05f)
                return;

            voiced = v; hz = hzIn; inCents = inCentsIn; outCents = outCentsIn; outMidi = outMidiIn;
            repaint();
        }

        void paint (Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat();
            const float cx = b.getCentreX();
            const float cy = b.getHeight() - 26.0f;
            const float R  = jmin (b.getWidth() * 0.5f - 10.0f, cy - 16.0f);

            const float a0 = MathConstants<float>::pi;
            const float a1 = MathConstants<float>::twoPi;
            const float aMid = MathConstants<float>::pi * 1.5f;

            const auto angleFor = [a0, a1] (float cents)
            {
                return a0 + (jlimit (-50.0f, 50.0f, cents) + 50.0f) / 100.0f * (a1 - a0);
            };

            const PathStrokeType thick (8.0f, PathStrokeType::curved, PathStrokeType::rounded);

            // track
            Path track;
            track.addCentredArc (cx, cy, R, R, 0.0f, a0, a1, true);
            g.setColour (col::track);
            g.strokePath (track, thick);

            // ticks
            for (float c : { -50.0f, -25.0f, 0.0f, 25.0f, 50.0f })
            {
                const float a = angleFor (c);
                const float inner = (c == 0.0f) ? R - 12.0f : R - 9.0f;
                const float outer = (c == 0.0f) ? R + 6.0f  : R + 3.0f;
                const Point<float> p1 (cx + inner * std::sin (a), cy - inner * std::cos (a));
                const Point<float> p2 (cx + outer * std::sin (a), cy - outer * std::cos (a));
                g.setColour (c == 0.0f ? col::dim.withAlpha (0.9f) : col::track.brighter (0.35f));
                g.drawLine ({ p1, p2 }, c == 0.0f ? 1.6f : 1.1f);
            }

            if (voiced)
            {
                const float ao = angleFor (outCents);

                Path val;
                val.addCentredArc (cx, cy, R, R, 0.0f, jmin (aMid, ao), jmax (aMid, ao), true);
                g.setColour (col::accent);
                g.strokePath (val, thick);

                drawMarker (g, cx, cy, R, angleFor (inCents), col::amber, false);
                drawMarker (g, cx, cy, R, ao, col::accent, true);
            }

            // note name + frequency in the middle of the arc
            g.setFont (uiFont (34.0f, true));
            g.setColour (voiced ? col::text : col::dim.withAlpha (0.6f));
            g.drawText (voiced ? noteName ((int) std::lround (outMidi)) : String ("--"),
                        (int) (cx - 80.0f), (int) (cy - 68.0f), 160, 42,
                        Justification::centred, false);

            g.setFont (uiFont (10.5f));
            g.setColour (col::dim);
            g.drawText (voiced ? String::formatted ("%.1f Hz", hz) : String ("no pitch"),
                        (int) (cx - 80.0f), (int) (cy - 26.0f), 160, 16,
                        Justification::centred, false);

            // signed cents readout under the arc
            g.setFont (uiFont (11.5f, true));
            g.setColour (voiced ? col::accent : col::dim);
            g.drawText (voiced ? String::formatted ("%+.0f ct", outCents) : String ("--"),
                        (int) (cx - 60.0f), (int) (b.getHeight() - 20.0f), 120, 16,
                        Justification::centred, false);
        }

    private:
        static void drawMarker (Graphics& g, float cx, float cy, float R, float a, Colour c, bool filled)
        {
            const float x = cx + R * std::sin (a);
            const float y = cy - R * std::cos (a);
            const float r = 6.0f;

            g.setColour (col::bg);
            g.fillEllipse (x - r - 1.0f, y - r - 1.0f, (r + 1.0f) * 2.0f, (r + 1.0f) * 2.0f);

            if (filled)
            {
                g.setColour (c);
                g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
            }
            else
            {
                g.setColour (c);
                g.drawEllipse (x - r + 1.0f, y - r + 1.0f, (r - 1.0f) * 2.0f, (r - 1.0f) * 2.0f, 2.0f);
            }
        }

        bool  voiced = false;
        float hz = 0.0f, inCents = 0.0f, outCents = 0.0f, outMidi = 0.0f;
    };

    //==========================================================================
    /** Two-octave-ish piano strip (C2..B5) showing the target scale and the
        currently sung / targeted notes. */
    class Keyboard : public Component
    {
    public:
        static constexpr int kLow = 36, kHigh = 83, kNumWhite = 28;

        void setState (bool voicedIn, int detected, int target, int key, int scale)
        {
            if (voicedIn == voiced && detected == detNote && target == tgtNote
                 && key == curKey && scale == curScale)
                return;

            voiced = voicedIn; detNote = detected; tgtNote = target; curKey = key; curScale = scale;
            repaint();
        }

        void paint (Graphics& g) override
        {
            std::array<Rectangle<float>, kHigh - kLow + 1> whiteRects, blackRects;

            const float ww = (float) getWidth() / (float) kNumWhite;
            const float H  = (float) getHeight();
            const float bw = ww * 0.62f;
            const float bh = H * 0.62f;

            int wIdx = 0;
            for (int m = kLow; m <= kHigh; ++m)
            {
                if (! isBlackKey (m))
                {
                    whiteRects[(size_t) (m - kLow)] = { wIdx * ww + 0.5f, 0.0f, ww - 1.0f, H - 1.0f };
                    ++wIdx;
                }
                else
                {
                    blackRects[(size_t) (m - kLow)] = { wIdx * ww - bw * 0.5f, 0.0f, bw, bh };
                }
            }

            const auto rectFor = [&] (int m) -> Rectangle<float>
            {
                return isBlackKey (m) ? blackRects[(size_t) (m - kLow)] : whiteRects[(size_t) (m - kLow)];
            };

            // base keys
            for (int m = kLow; m <= kHigh; ++m)
            {
                const bool black = isBlackKey (m);
                const auto r = rectFor (m);

                g.setColour (black ? col::bg.brighter (0.22f) : col::panelHi);
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (col::stroke);
                g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);

                if (voxtune::scaleContainsPitchClass (curKey, curScale, ((m % 12) + 12) % 12))
                {
                    g.setColour (col::accent);
                    g.fillRoundedRectangle (r.withTop (r.getBottom() - 5.0f).reduced (2.5f, 1.0f), 2.0f);
                }
            }

            // live highlights
            const auto highlight = [&] (int m, Colour fill, Colour line)
            {
                if (m < kLow || m > kHigh)
                    return;

                const auto r = rectFor (m);
                g.setColour (fill);
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (line);
                g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.5f);
            };

            if (voiced && detNote != tgtNote)
                highlight (detNote, col::amber.withAlpha (0.22f), col::amber);

            if (voiced)
                highlight (tgtNote, col::accent.withAlpha (0.32f), col::accent);

            // octave labels
            g.setFont (uiFont (9.0f));
            g.setColour (col::dim);
            for (int m = kLow; m <= kHigh; ++m)
                if (m % 12 == 0)
                    g.drawText (noteName (m),
                                whiteRects[(size_t) (m - kLow)].withTop (H - 22.0f).withHeight (13.0f).toNearestInt(),
                                Justification::centred, false);
        }

    private:
        bool voiced = false;
        int  detNote = -1, tgtNote = -1, curKey = 0, curScale = 1;
    };

    //==========================================================================
    class LevelMeter : public Component
    {
    public:
        void setLevel (float rms)
        {
            const float db = Decibels::gainToDecibels (rms, -60.0f);
            const float v  = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);

            if (std::abs (v - level) > 0.008f)
            {
                level = v;
                repaint();
            }
        }

        void paint (Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            g.setColour (col::track);
            g.fillRoundedRectangle (r, 3.0f);

            if (level > 0.001f)
            {
                g.setColour (level > 0.9f ? col::amber : col::accent);
                g.fillRoundedRectangle (r.withWidth (jmax (4.0f, r.getWidth() * level)), 3.0f);
            }
        }

    private:
        float level = 0.0f;
    };
} // anonymous namespace

//==============================================================================
// Editor implementation
//==============================================================================
struct VoxTuneAudioProcessorEditor::Impl : public juce::Component
{
    explicit Impl (VoxTuneAudioProcessor& p)
        : proc (p)
    {
        setLookAndFeel (&lnf);

        addAndMakeVisible (arc);
        addAndMakeVisible (keyboard);
        addAndMakeVisible (meter);
        addAndMakeVisible (bypassButton);
        addAndMakeVisible (keyBox);
        addAndMakeVisible (scaleBox);

        for (auto* k : { &knobRetune, &knobAmount, &knobTolerance, &knobMix, &knobGain, &knobTranspose })
            addAndMakeVisible (*k);

        // --- combos -----------------------------------------------------------
        keyBox.addItemList ({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);

        int numScales = 0;
        const voxtune::ScaleInfo* table = voxtune::getScaleTable (numScales);
        for (int i = 0; i < numScales; ++i)
            scaleBox.addItem (table[i].name, i + 1);

        // --- bypass -----------------------------------------------------------
        bypassButton.setButtonText ("BYPASS");
        bypassButton.setClickingTogglesState (true);

        // --- attachments --------------------------------------------------------
        auto& state = proc.apvts;

        aRetune    = std::make_unique<juce::SliderParameterAttachment> (*state.getParameter ("retune"),    knobRetune.slider);
        aAmount    = std::make_unique<juce::SliderParameterAttachment> (*state.getParameter ("amount"),    knobAmount.slider);
        aTolerance = std::make_unique<juce::SliderParameterAttachment> (*state.getParameter ("tolerance"), knobTolerance.slider);
        aMix       = std::make_unique<juce::SliderParameterAttachment> (*state.getParameter ("mix"),       knobMix.slider);
        aGain      = std::make_unique<juce::SliderParameterAttachment> (*state.getParameter ("gain"),      knobGain.slider);
        aTranspose = std::make_unique<juce::SliderParameterAttachment> (*state.getParameter ("transpose"), knobTranspose.slider);

        aKey    = std::make_unique<juce::ComboBoxParameterAttachment> (*state.getParameter ("key"),   keyBox);
        aScale  = std::make_unique<juce::ComboBoxParameterAttachment> (*state.getParameter ("scale"), scaleBox);
        aBypass = std::make_unique<juce::ButtonParameterAttachment>   (*state.getParameter ("bypass"), bypassButton);

        refresh();
    }

    ~Impl() override
    {
        setLookAndFeel (nullptr);
    }

    //--------------------------------------------------------------------------
    void refresh()
    {
        const bool  v   = proc.live.voiced.load();
        const float det = proc.live.detectionMidi.load();
        const float out = proc.live.outMidi.load();
        const float tgt = proc.live.targetMidi.load();
        const float hz  = proc.live.detectedHz.load();
        const float rms = proc.live.inputRms.load();

        const auto raw = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };

        const int transpose = juce::roundToInt (raw ("transpose"));
        const int key       = juce::roundToInt (raw ("key"));
        const int scale     = juce::roundToInt (raw ("scale"));

        const float inCents  = (det - (tgt - (float) transpose)) * 100.0f;
        const float outCents = (out - tgt) * 100.0f;

        arc.setState (v, hz, inCents, outCents, out);
        keyboard.setState (v, juce::roundToInt (det) - transpose, juce::roundToInt (tgt) - transpose, key, scale);
        meter.setLevel (rms);

        knobRetune.setValueText    (juce::String (juce::roundToInt (raw ("retune"))) + " ms");
        knobAmount.setValueText    (juce::String (juce::roundToInt (raw ("amount"))) + " %");
        knobTolerance.setValueText (juce::String::formatted ("%.1f ct", raw ("tolerance")));
        knobMix.setValueText       (juce::String (juce::roundToInt (raw ("mix"))) + " %");
        knobGain.setValueText      (juce::String::formatted ("%+.1f dB", raw ("gain")));
        knobTranspose.setValueText (juce::String::formatted ("%+d st", juce::roundToInt (raw ("transpose"))));

        repaint();          // header labels / card frames rarely change, cheap enough
    }

    //--------------------------------------------------------------------------
    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);

        g.setGradientFill (ColourGradient (col::panel.withAlpha (0.55f), 0.0f, 0.0f,
                                           col::bg, 0.0f, (float) getHeight(), false));
        g.fillRect (getLocalBounds());

        // ---- header ------------------------------------------------------------
        g.setColour (col::accent);
        g.fillRoundedRectangle (18.0f, 21.0f, 11.0f, 11.0f, 3.0f);

        g.setFont (uiFont (19.0f, true));
        g.setColour (col::text);
        g.drawText ("VOXTUNE", 36, 13, 140, 26, Justification::centredLeft, false);

        g.setFont (uiFont (9.0f, true));
        g.setColour (col::dim);
        g.drawText ("PITCH CORRECTION", 150, 19, 160, 16, Justification::centredLeft, false);

        // small captions next to the header combos
        g.setColour (col::dim);
        g.setFont (uiFont (9.0f, true));
        g.drawText ("KEY", keyBox.getBounds().withX (keyBox.getX() - 34).withWidth (30),
                    Justification::centredRight, false);
        g.drawText ("SCALE", scaleBox.getBounds().withX (scaleBox.getX() - 48).withWidth (44),
                    Justification::centredRight, false);

        // ---- cards -------------------------------------------------------------
        drawCard (g, leftCardR,   "PITCH");
        drawCard (g, rightCardR,  "PARAMETERS");
        drawCard (g, bottomCardR, "TARGET SCALE");

        // ---- footer text ---------------------------------------------------------
        g.setFont (uiFont (10.0f));
        g.setColour (col::dim);
        g.drawText ("INPUT", getLocalBounds().withTrimmedLeft (18).withTrimmedBottom (8).withHeight (16),
                    Justification::centredLeft, false);

        if (! statusR.isEmpty())
        {
            const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 48000.0;
            const auto info = String::formatted ("LATENCY  %.0f ms   |   %.1f kHz",
                                                 1000.0 * proc.getLatencySamples() / sr, sr * 0.001);
            g.drawText (info, statusR, Justification::centredRight, false);
        }
    }

    //--------------------------------------------------------------------------
    void resized() override
    {
        auto area = getLocalBounds().reduced (18, 0);
        area.removeFromTop (56);

        bottomCardR = area.removeFromBottom (156);
        area.removeFromBottom (12);

        leftCardR = area.removeFromLeft (252);
        area.removeFromLeft (12);
        rightCardR = area;

        // ---- header controls ---------------------------------------------------
        bypassButton.setBounds (getWidth() - 18 - 88, 16, 88, 28);
        scaleBox.setBounds (bypassButton.getX() - 10 - 150, 16, 150, 28);
        keyBox.setBounds (scaleBox.getX() - 10 - 76, 16, 76, 28);

        // ---- pitch card ----------------------------------------------------------
        arc.setBounds (leftCardR.reduced (8).withTrimmedTop (22));

        // ---- parameter grid (3 x 2) -------------------------------------------------
        {
            auto grid = rightCardR.reduced (10).withTrimmedTop (24);
            const int cellW = grid.getWidth() / 3;
            const int cellH = grid.getHeight() / 2;

            Knob* knobs[6] = { &knobRetune, &knobAmount, &knobTolerance, &knobMix, &knobGain, &knobTranspose };
            for (int i = 0; i < 6; ++i)
                knobs[i]->setBounds (grid.getX() + (i % 3) * cellW, grid.getY() + (i / 3) * cellH, cellW, cellH);
        }

        // ---- keyboard card ---------------------------------------------------------
        {
            auto inner = bottomCardR.reduced (10).withTrimmedTop (22);
            keyboard.setBounds (inner.removeFromTop (96));
            inner.removeFromTop (8);

            auto row = inner.removeFromTop (18);
            meter.setBounds (row.removeFromLeft (180).withSizeKeepingCentre (180, 6));
            statusR = row.reduced (10, 0);
        }
    }

    //--------------------------------------------------------------------------
    static void drawCard (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (col::panel);
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (col::stroke);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);

        auto t = r.reduced (12);
        t = t.removeFromTop (22);

        g.setColour (col::dim);
        g.setFont (uiFont (9.5f, true));
        g.drawText (title, t, juce::Justification::centredLeft, false);
    }

    //--------------------------------------------------------------------------
    VoxTuneAudioProcessor& proc;

    VoxLookAndFeel lnf;

    PitchArc  arc;
    Keyboard  keyboard;
    LevelMeter meter;

    Knob knobRetune    { "RETUNE SPEED" };
    Knob knobAmount    { "AMOUNT" };
    Knob knobTolerance { "TOLERANCE" };
    Knob knobMix       { "MIX" };
    Knob knobGain      { "OUTPUT GAIN" };
    Knob knobTranspose { "TRANSPOSE" };

    juce::ComboBox      keyBox, scaleBox;
    juce::ToggleButton  bypassButton;

    juce::Rectangle<int> leftCardR, rightCardR, bottomCardR, statusR;

    std::unique_ptr<juce::SliderParameterAttachment>    aRetune, aAmount, aTolerance, aMix, aGain, aTranspose;
    std::unique_ptr<juce::ComboBoxParameterAttachment>  aKey, aScale;
    std::unique_ptr<juce::ButtonParameterAttachment>    aBypass;
};

//==============================================================================
// Editor shell
//==============================================================================
VoxTuneAudioProcessorEditor::VoxTuneAudioProcessorEditor (VoxTuneAudioProcessor& p)
    : juce::AudioProcessorEditor (p),
      impl (std::make_unique<Impl> (p)),
      processor (p)
{
    setOpaque (true);
    addAndMakeVisible (*impl);
    setResizable (false, false);
    setSize (780, 480);
    startTimerHz (30);
}

VoxTuneAudioProcessorEditor::~VoxTuneAudioProcessorEditor()
{
    stopTimer();
}

void VoxTuneAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff0b0e13));
}

void VoxTuneAudioProcessorEditor::resized()
{
    impl->setBounds (getLocalBounds());
}

void VoxTuneAudioProcessorEditor::timerCallback()
{
    impl->refresh();
}
