#pragma once
class App;
class DevLogController;
namespace tonal {
class GraphicsSafety;
// Liga os sinais já existentes do Tonalify ao log de sistema. Só escuta: não muda o motor nem a fila.
void connectDevLog(App &app, DevLogController &log);
void connectGraphicsLog(GraphicsSafety &graphics);
}
