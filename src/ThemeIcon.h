#pragma once

#include <QIcon>
#include <QImage>
#include <QList>
#include <QStringList>
#include <QVariantMap>

// Ícone do app com as cores de um tema, como o alias HubIcon<Tema> do Android.
// Tonalify e IndieTonal usam na janela; no Windows também nos atalhos do usuário.
namespace tonal::themeicon {

// Desenhos do ícone em 16–256 px. Tema com iconImage (Natal) usa o PNG dos recursos
// (:/themes/resources/<iconImage>); os demais desenham círculo e barras nas cores do tema.
QList<QImage> images(const QVariantMap &theme);
QIcon icon(const QVariantMap &theme);

// Windows: grava o ícone do tema em %LOCALAPPDATA%/Tonal/theme-icons/<tema>-<hash>.ico e
// aponta para ele os atalhos do usuário (Menu Iniciar, Área de Trabalho e barra de tarefas)
// cujo destino é um dos programas indicados (caminhos absolutos). O tema Tonal Azul volta ao
// ícone do próprio .exe. Só altera atalhos dos programas desta instalação, numa thread do
// pool, sem tocar em nada além do ícone. rememberForHub guarda o .ico atual para a janela
// do Tonal Hub, que não tem tema próprio e segue o do Tonalify.
void applyToShortcuts(const QVariantMap &theme, const QStringList &programs, bool rememberForHub);

// Arquivo .ico gravado pelo Tonalify para o tema atual (vazio no Tonal Azul ou sem arquivo).
QString savedShortcutIcon();

} // namespace tonal::themeicon
