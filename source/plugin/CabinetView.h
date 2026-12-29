#pragma once

#include "ModuleKnob.h"
#include "PatchView.h"

#include <map>
#include <memory>
#include <optional>

namespace mm
{

class CabinetCanvas;

/** One module as a front panel: knobs, jacks, a lamp that bypasses it. Mouse work on anything but the knobs is
    done by the canvas, because cables and moving modules cross the borders of a panel. */
class ModuleView final : public juce::Component, public juce::TooltipClient
{
public:
    static constexpr int kHeight = 352, kTitle = 26, kKnobWidth = 62, kKnobHeight = 64, kJackWidth = 46, kJackHeight = 40;

    struct Socket
    {
        Jack jack;
        bool isOutput = false;
        SignalType type = SignalType::audio;
        juce::String name;
        juce::Rectangle<int> cell;
        [[nodiscard]] juce::Point<int> centre() const { return { cell.getCentreX(), cell.getY() + 13 }; }
    };

    ModuleView (CabinetCanvas&, PluginProcessor&, const Patch&, const std::string& id, bool isCompact);

    [[nodiscard]] static int widthOf (const ModuleType&, const RackModule*, bool isCompact);

    /** Values, bypass and shared mark; the module's type and size stay. */
    void show (const Patch&);
    void follow();

    [[nodiscard]] const std::string& id() const noexcept { return id_; }
    [[nodiscard]] bool isCompact() const noexcept { return compact_; }
    [[nodiscard]] const std::vector<Socket>& sockets() const noexcept { return sockets_; }
    [[nodiscard]] const Socket* socketAt (juce::Point<int>) const;

    enum class Part { lamp, remove, title, body };
    [[nodiscard]] Part partAt (juce::Point<int>) const;
    [[nodiscard]] bool canBypass() const noexcept { return ! type_.info->inputs.empty() && ! type_.info->outputs.empty(); }
    [[nodiscard]] bool isRack() const noexcept { return rack_ != nullptr; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

private:
    [[nodiscard]] static std::vector<std::size_t> shownParameters (const ModuleType&, const RackModule*, bool isCompact);

    CabinetCanvas& canvas_;
    std::string id_;
    const RackModule* rack_;
    const ModuleType& type_;
    bool compact_, bypassed_ = false, shared_ = false;
    juce::String title_;
    std::vector<Socket> sockets_;
    std::vector<std::size_t> parameters_;
    std::vector<std::unique_ptr<ParameterKnob>> rackKnobs_;
    std::vector<std::unique_ptr<ModuleKnob>> ownKnobs_;
};

/** The whole cabinet at its natural size: rows of modules, and the cables in front of them. */
class CabinetCanvas final : public juce::Component
{
public:
    enum class Cables { all, own, touched, none };

    explicit CabinetCanvas (PluginProcessor&);

    std::function<void()> onChange;                    ///< selection, size or patch
    std::function<void (const juce::String&)> onSay;
    std::function<void (float factor, juce::Point<float> at)> onZoom;
    std::function<void (juce::Point<int> by)> onPan;
    std::function<void()> onDragNearEdge;

    /** Takes over what the processor has. */
    void refresh();
    void follow();

    void setCables (Cables);
    [[nodiscard]] const Patch& patch() const noexcept { return patch_; }
    [[nodiscard]] const Cable* selected() const;
    void setSelectedGain (float);
    void removeSelected();

    /** Adds a module where the layout has room, or in front of the module at a point. */
    void add (std::string_view type, std::optional<juce::Point<int>> at = {});
    void previewAdd (std::optional<juce::Point<int>> at);

    [[nodiscard]] ModuleView* view (std::string_view id) const;
    [[nodiscard]] std::optional<juce::Point<int>> socketPosition (const Jack&, bool isOutput) const;
    [[nodiscard]] const ModuleView::Socket* socketAt (juce::Point<int>) const;
    [[nodiscard]] int usedHeight() const;

    void press (const juce::MouseEvent&, ModuleView*);
    void drag (const juce::MouseEvent&);
    void release (const juce::MouseEvent&);
    void hover (juce::Point<int>);
    void hoverEnds();
    void toggleCompact (const std::string& id);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override { press (e, nullptr); }
    void mouseDrag (const juce::MouseEvent& e) override { drag (e); }
    void mouseUp (const juce::MouseEvent& e) override { release (e); }
    void mouseMove (const juce::MouseEvent& e) override { hover (e.getPosition()); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    static constexpr int kMargin = 20, kRail = 13, kPitch = ModuleView::kHeight + 2 * kRail, kUsualWidth = 1800;

    struct Front final : juce::Component
    {
        explicit Front (CabinetCanvas& c) : canvas (c) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override { canvas.paintFront (g); }
        CabinetCanvas& canvas;
    };

    struct Drawn { std::size_t cable; juce::Path path; juce::Colour colour; bool isUsual; };

    struct CableDrag
    {
        Jack fixed;
        bool fixedIsOutput = true;
        std::optional<Cable> original; ///< the cable whose end has been pulled out
        juce::Point<int> position;
        const ModuleView::Socket* target = nullptr; ///< an input, or an output that is to feed the original's input instead
        juce::String problem;
        juce::Rectangle<int> area; ///< that it covers in the picture
    };

    struct ModuleDrag { std::string id; juce::Point<int> start, position; bool hasMoved = false; };

    void apply (const Patch&);
    void say (const juce::String&);
    void layOut();
    void drawCables();
    void paintFront (juce::Graphics&);
    void changed();
    [[nodiscard]] int widthOf (const std::string& id) const;
    [[nodiscard]] CabinetLayout::Place placeAt (juce::Point<int>, const std::string& except) const;
    [[nodiscard]] std::optional<std::size_t> cableAt (juce::Point<int>) const;
    [[nodiscard]] bool isShown (const Drawn&) const;
    [[nodiscard]] bool isTouched (const Cable&) const;
    [[nodiscard]] Patch withCable (const CableDrag&) const;
    void showMenu (juce::Point<int>, ModuleView*);
    [[nodiscard]] static juce::Path hang (juce::Point<int> from, juce::Point<int> to);

    PluginProcessor& processor_;
    Patch patch_;
    CabinetLayout layout_;
    std::vector<Cable> loops_;
    std::map<std::string, std::unique_ptr<ModuleView>, std::less<>> views_;
    std::vector<Drawn> drawn_;
    Cables mode_ = Cables::own;

    std::optional<std::pair<Jack, Jack>> selected_;
    std::optional<std::pair<Jack, bool>> hovered_; ///< jack and whether it is an output
    std::string hoveredModule_;
    std::optional<CableDrag> cableDrag_;
    std::optional<ModuleDrag> moduleDrag_;
    std::optional<juce::Point<int>> preview_, pan_;
    Front front_ { *this };
};

/** The page: tools, a drawer with modules to add, and the cabinet, which can be zoomed and scrolled. */
class CabinetView final : public juce::Component, private juce::ChangeListener, private juce::Timer
{
public:
    explicit CabinetView (PluginProcessor&);
    ~CabinetView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    [[nodiscard]] CabinetCanvas& canvas() noexcept { return canvas_; }
    [[nodiscard]] float zoom() const noexcept { return zoom_; }
    void setZoom (float, std::optional<juce::Point<float>> around = {}); ///< a point of the canvas that stays where it is
    void fit();

private:
    class Drawer;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void showSelection();

    PluginProcessor& processor_;
    CabinetCanvas canvas_;
    juce::Component stage_;
    juce::Viewport viewport_;
    std::unique_ptr<Drawer> drawer_;
    std::unique_ptr<PatchView> list_;
    float zoom_ = 0.6f;
    bool isBuilt_ = false;
    int messageTicks_ = 0;

    juce::TextButton add_ { "MODULES" }, undo_ { "UNDO" }, redo_ { "REDO" }, smaller_ { "-" }, larger_ { "+" }, fit_ { "FIT" }, classic_ { "CLASSIC PATCH" }, asList_ { "LIST" }, remove_ { "REMOVE" };
    juce::ComboBox cables_;
    juce::Label message_, cable_;
    juce::Slider gain_;
};

} // namespace mm
