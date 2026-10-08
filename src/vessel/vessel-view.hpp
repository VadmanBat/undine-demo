#pragma once
// Created by Vadim on 07.10.2026.

#include "app/query-mode.hpp"
#include "undine/state.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <QColor>
#include <QPainterPath>
#include <QString>
#include <QWidget>

class QHideEvent;
class QMouseEvent;
class QPainter;
class QPaintEvent;
class QShowEvent;
class QTimer;

// Sight glass of a closed vessel at the state the user dialed in.
class VesselView : public QWidget {
    Q_OBJECT

    enum class Regime : std::uint8_t { Invalid, Liquid, Vapor, Saturation, Mixture, Fluid };
    enum class Surge : std::uint8_t { None, BoilOff, Condense };

    struct Target {
        Regime regime         = Regime::Invalid;
        double fraction       = 0;
        double contrast       = 0;
        double haze           = 0;
        double heat           = 0;
        double motion         = 0.4;
        double boil           = 0;
        double body           = 0;
        double wall           = 0;
        double opalescence    = 0;
        double capillary      = 0;
        double bubble_scale   = 0;
        double bubble_rate    = 0;
        bool has_liquid       = false;
        double liquid_density = 0;
        double vapor_density  = 0;
        double viscosity      = 0;
        double tension        = 0;
        QString caption;
        QColor accent;
    };

    struct Particle {
        float x      = 0;
        float y      = 0;
        float radius = 0;
        float speed  = 0;
        float phase  = 0;
        float life   = 0;
        float drift  = 0;
        float fade   = 0;
        float home   = 0;
    };

    struct Ripple {
        float x   = 0;
        float y   = 0;
        float age = -1;
        float amp = 0;
    };

    Regime regime_              = Regime::Invalid;
    Surge surge_                = Surge::None;
    bool clock_ready_           = false;
    bool surge_emit_            = false;
    double fraction_            = 0;
    double target_fraction_     = 0;
    double contrast_            = 0;
    double target_contrast_     = 0;
    double haze_                = 0;
    double target_haze_         = 0;
    double heat_                = 0;
    double target_heat_         = 0;
    double motion_              = 0.4;
    double target_motion_       = 0.4;
    double boil_                = 0;
    double target_boil_         = 0;
    double flash_               = 0;
    double body_                = 0;
    double target_body_         = 0;
    double wall_                = 0;
    double target_wall_         = 0;
    double opalescence_         = 0;
    double target_opalescence_  = 0;
    double capillary_           = 0;
    double target_capillary_    = 0;
    double bubble_scale_        = 0;
    double target_bubble_scale_ = 0;
    double bubble_rate_         = 0;
    double target_bubble_rate_  = 0;
    double liquid_density_      = 0;
    double vapor_density_       = 0;
    double viscosity_           = 0;
    double tension_             = 0;
    double wave_                = 0;
    double time_                = 0;
    double spawn_               = 0;
    double tick_veil_           = 0;
    double mist_                = 0;
    double surge_age_           = 0;
    double surge_from_          = 1;
    std::uint32_t rng_          = 0xA341316Cu;
    std::chrono::steady_clock::time_point clock_{};
    std::array<Particle, 96> bubbles_{};
    std::array<Particle, 18> drops_{};
    std::array<Particle, 24> rain_{};
    std::array<Ripple, 4> ripples_{};
    QString caption_;
    QString pending_caption_;
    QColor accent_;
    QTimer* timer_ = nullptr;

    [[nodiscard]] float unit();
    [[nodiscard]] QRectF shell_rect() const;
    [[nodiscard]] QRectF glass_rect() const;
    void boil_field(double nx, double height, double& lift, double& slope) const;
    [[nodiscard]] double ripple_lift(double nx) const;
    // Normalized depth of the interface. 0 is the top of the glass, 1 is the bottom.
    // surface_rest omits the click wave and the bubble dome, so condensate does not ride them.
    [[nodiscard]] double surface_rest(double nx, double height) const;
    [[nodiscard]] double surface_at(double nx, double height) const;
    void caustic_shift(double u, double v, double height, double& kx, double& ky) const;
    [[nodiscard]] double interface_weight() const;
    [[nodiscard]] QPainterPath liquid_column(const QRectF& glass) const;

    [[nodiscard]] float rise_speed(float radius, double height) const;
    [[nodiscard]] float sized_drop(float roll) const;
    [[nodiscard]] bool hits_liquid(const QPointF& at, float& nx, float& ny) const;
    void seed_field();
    void birth_bubble(Particle& bubble, const QRectF& glass, bool column);
    void place_drop(Particle& drop, const QRectF& glass, bool high);
    void disturb(float nx, float ny);

    [[nodiscard]] Target from_single(const undine::State& state) const;
    [[nodiscard]] Target from_saturation(const undine::Saturation& saturation) const;
    [[nodiscard]] Target from_quality(double pressure, double quality) const;
    [[nodiscard]] Target evaluate(QueryMode mode, double pressure, double temperature, double quality) const;
    void apply_target(const Target& target);

    void advance_surge(double dt);
    void advance_rain(double dt, const QRectF& glass);
    void advance(double dt);
    void tick();

    void draw_shell(QPainter& painter, const QRectF& shell) const;
    void draw_vapor(QPainter& painter, const QRectF& glass) const;
    void draw_liquid(QPainter& painter, const QRectF& glass, double alpha, bool shaped) const;
    void draw_heat(QPainter& painter, const QRectF& glass) const;
    void draw_opalescence(QPainter& painter, const QRectF& glass) const;
    void draw_sheen(QPainter& painter, const QRectF& glass) const;
    void draw_ticks(QPainter& painter, const QRectF& glass) const;
    void draw_caption(QPainter& painter) const;
    void draw_caustics(QPainter& painter, const QRectF& glass, bool shaped, double presence) const;
    void draw_surface_light(QPainter& painter, const QRectF& glass, double presence) const;
    void draw_meniscus(QPainter& painter, const QRectF& glass, double presence) const;
    void draw_glint(QPainter& painter, const QRectF& glass, double presence) const;
    void draw_ripples(QPainter& painter, const QRectF& glass) const;
    void draw_boil_mist(QPainter& painter, const QRectF& glass) const;
    void draw_bubbles(QPainter& painter, const QRectF& glass) const;
    void draw_drops(QPainter& painter, const QRectF& glass) const;
    void draw_rain(QPainter& painter, const QRectF& glass) const;
    void draw_surge_glow(QPainter& painter, const QRectF& glass) const;
    void draw_fluid(QPainter& painter, const QRectF& glass);

public:
    explicit VesselView(QWidget* parent = nullptr);

    // Pressure is in pascals, temperature in kelvin, quality is the vapor mass fraction.
    void setPoint(QueryMode mode, double pressure, double temperature, double quality);

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
};
