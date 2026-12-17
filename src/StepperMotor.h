// Clase reutilizable para un motor 28BYJ-48 + ULN2003 con AccelStepper.
// Trabaja en grados de la SALIDA del mecanismo y respeta límites de seguridad.
#pragma once
#include <Arduino.h>
#include <AccelStepper.h>

class StepperMotor {
 public:
  // Pines en el orden de las entradas de la ULN2003: IN1, IN2, IN3, IN4.
  StepperMotor(const char* name, uint8_t in1, uint8_t in2, uint8_t in3, uint8_t in4,
               float stepsPerRev, float gearRatio, float maxSpeed, float acceleration,
               float minDeg, float maxDeg)
      : name_(name),
        // HALF4WIRE exige el orden IN1, IN3, IN2, IN4.
        stepper_(AccelStepper::HALF4WIRE, in1, in3, in2, in4),
        stepsPerRev_(stepsPerRev),
        gearRatio_(gearRatio),
        maxSpeed_(maxSpeed),
        acceleration_(acceleration),
        minDeg_(minDeg),
        maxDeg_(maxDeg) {}

  void begin() {
    stepper_.setMaxSpeed(maxSpeed_);
    stepper_.setAcceleration(acceleration_);
    stepper_.disableOutputs();  // arranca con las bobinas apagadas
  }

  // Pasos por vuelta de la SALIDA del mecanismo (incluye el engranaje).
  float stepsPerOutputRev() const { return stepsPerRev_ * gearRatio_; }
  long degToSteps(float deg) const { return lround(deg / 360.0f * stepsPerOutputRev()); }
  float stepsToDeg(long steps) const { return steps * 360.0f / stepsPerOutputRev(); }

  float minDeg() const { return minDeg_; }
  float maxDeg() const { return maxDeg_; }
  const char* name() const { return name_; }
  float positionDeg() { return stepsToDeg(stepper_.currentPosition()); }
  bool isMoving() { return stepper_.distanceToGo() != 0; }
  float targetDeg() { return stepsToDeg(stepper_.targetPosition()); }
  long position() { return stepper_.currentPosition(); }

  // Marca la posición actual como 0 grados (referencia puesta por el usuario).
  void setZero() {
    stepper_.setCurrentPosition(0);
    stepper_.disableOutputs();
    wasMoving_ = false;
  }

  // Movimiento relativo en grados; se recorta a los límites.
  void moveByDegrees(float deg) { moveToDegrees(stepsToDeg(stepper_.targetPosition()) + deg); }

  // Movimiento absoluto en grados (respecto al cero); se recorta a los límites.
  void moveToDegrees(float deg) {
    deg = constrain(deg, minDeg_, maxDeg_);
    stepper_.moveTo(degToSteps(deg));
  }

  // Movimiento continuo hacia un límite (dir = +1 o -1) mientras se mantenga el botón.
  void jog(int dir) { moveToDegrees(dir > 0 ? maxDeg_ : minDeg_); }

  // Frenado suave: se detiene lo antes posible respetando la aceleración.
  void stopSmooth() { stepper_.stop(); }

  // Se llama en cada vuelta del loop().
  void update() {
    if (isMoving()) {
      stepper_.run();
      wasMoving_ = true;
    } else if (wasMoving_) {
      stepper_.disableOutputs();  // detenido: bobinas apagadas, menos consumo y calor
      wasMoving_ = false;
    }
  }

 private:
  const char* name_;
  AccelStepper stepper_;
  float stepsPerRev_, gearRatio_, maxSpeed_, acceleration_;
  float minDeg_, maxDeg_;
  bool wasMoving_ = false;
};
