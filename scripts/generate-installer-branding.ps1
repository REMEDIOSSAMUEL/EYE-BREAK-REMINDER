$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$assets = Join-Path $PSScriptRoot '../assets'
$icon = [Drawing.Image]::FromFile((Join-Path $assets 'App.png'))
$scale = 3
try {
  foreach ($kind in 'header','wizard') {
    $header = $kind -eq 'header'
    $width, $height = if ($header) { 150,57 } else { 164,314 }
    $bitmap = [Drawing.Bitmap]::new($width*$scale,$height*$scale,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    try {
      $graphics.ScaleTransform($scale,$scale)
      $graphics.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
      $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
      $graphics.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
      if ($header) {
        $graphics.Clear([Drawing.Color]::White)
        $graphics.DrawImage($icon,[Drawing.RectangleF]::new(103,6,43,43))
      } else {
        $rect = [Drawing.Rectangle]::new(0,0,$width,$height)
        $gradient = [Drawing.Drawing2D.LinearGradientBrush]::new(
          $rect,[Drawing.Color]::FromArgb(19,42,70),[Drawing.Color]::FromArgb(16,84,104),75)
        $ring = [Drawing.Pen]::new([Drawing.Color]::FromArgb(47,91,111),2)
        $title = [Drawing.Font]::new('Segoe UI',16,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
        $caption = [Drawing.Font]::new('Segoe UI',11,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
        try {
          $graphics.FillRectangle($gradient,$rect)
          $graphics.DrawEllipse($ring,22,56,120,120)
          $graphics.DrawImage($icon,[Drawing.RectangleF]::new(49,83,66,66))
          $graphics.DrawString(('Eye Break' + [char]10 + 'Reminder'),$title,[Drawing.Brushes]::White,18,197)
          $graphics.DrawString('A moment for your eyes.',$caption,[Drawing.Brushes]::WhiteSmoke,17,253)
        } finally {
          $caption.Dispose()
          $title.Dispose()
          $ring.Dispose()
          $gradient.Dispose()
        }
      }
      $bitmap.Save((Join-Path $assets "installer-$kind-3x.bmp"),[Drawing.Imaging.ImageFormat]::Bmp)
    } finally {
      $graphics.Dispose()
      $bitmap.Dispose()
    }
  }
} finally {
  $icon.Dispose()
}
