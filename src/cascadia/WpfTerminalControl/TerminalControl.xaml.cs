// <copyright file="TerminalControl.xaml.cs" company="Microsoft Corporation">
// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
// </copyright>

namespace Microsoft.Terminal.Wpf
{
    using System;
    using System.Threading;
    using System.Windows;
    using System.Windows.Automation.Peers;
    using System.Windows.Controls;
    using System.Windows.Input;
    using System.Windows.Media;
    using Task = System.Threading.Tasks.Task;

    /// <summary>
    /// A basic terminal control. This control can receive and render standard VT100 sequences.
    /// </summary>
    public partial class TerminalControl : UserControl
    {
        private int accumulatedDelta = 0;
        private bool internalScrollbarUpdate;

        /// <summary>
        /// Initializes a new instance of the <see cref="TerminalControl"/> class.
        /// </summary>
        public TerminalControl()
        {
            this.InitializeComponent();

            this.termContainer.TerminalScrolled += this.TermControl_TerminalScrolled;
            this.scrollbar.MouseWheel += this.Scrollbar_MouseWheel;

            this.GotFocus += this.TerminalControl_GotFocus;
        }

        /// <summary>
        /// Gets the current character rows available to the terminal.
        /// </summary>
        public int Rows => this.termContainer.Rows;

        /// <summary>
        /// Gets the current character columns available to the terminal.
        /// </summary>
        public int Columns => this.termContainer.Columns;

        /// <summary>
        /// Gets or sets a value indicating whether if the renderer should automatically resize to fill the control
        /// on user action.
        /// </summary>
        public bool AutoResize
        {
            get => this.termContainer.AutoResize;
            set => this.termContainer.AutoResize = value;
        }

        /// <summary>
        /// Sets the connection to a terminal backend.
        /// </summary>
        public ITerminalConnection Connection
        {
            set => this.termContainer.Connection = value;
        }

        /// <summary>
        /// Gets size of the terminal renderer.
        /// </summary>
        private Size TerminalRendererSize
        {
            get => this.termContainer.TerminalRendererSize;
        }

        /// <summary>
        /// Gets the selected text in the terminal, if there is any. If there is none, returns an empty string.
        /// </summary>
        /// <returns>Selected text, empty string if no content is selected.</returns>
        public string SelectedText => this.termContainer.GetSelectedText();

        /// <summary>
        /// Gets a value indicating whether the terminal contains an active selection.
        /// </summary>
        /// <returns>true if there is an active selection; otherwise, false.</returns>
        public bool IsSelectionActive => this.termContainer.IsSelectionActive();

        /// <summary>
        /// Sets the theme for the terminal. This includes font family, size, color, as well as background and foreground colors.
        /// </summary>
        /// <param name="theme">The color theme to use in the terminal.</param>
        /// <param name="fontFamily">The font family to use in the terminal.</param>
        /// <param name="fontSize">The font size to use in the terminal.</param>
        /// <param name="externalBackground">Color for the control background when the terminal window is smaller than the hosting WPF window.</param>
        public void SetTheme(TerminalTheme theme, string fontFamily, short fontSize, Color externalBackground = default)
        {
            PresentationSource source = PresentationSource.FromVisual(this);

            if (source == null)
            {
                return;
            }

            this.termContainer.SetTheme(theme, fontFamily, fontSize);

            // DefaultBackground uses Win32 COLORREF syntax which is BGR instead of RGB.
            byte b = Convert.ToByte((theme.DefaultBackground >> 16) & 0xff);
            byte g = Convert.ToByte((theme.DefaultBackground >> 8) & 0xff);
            byte r = Convert.ToByte(theme.DefaultBackground & 0xff);

            // Set the background color for the control only if one is provided.
            // This is only shown when the terminal renderer is smaller than the enclosing WPF window.
            if (externalBackground != default)
            {
                this.Background = new SolidColorBrush(externalBackground);
            }
        }

        /// <summary>
        /// Gets the selected text in the terminal, if there is any. If there is none, returns an empty string.
        /// </summary>
        /// <returns>Selected text, empty string if no content is selected.</returns>
        /// <remarks>New code should prefer the property accessor SelectedText.</remarks>
        public string GetSelectedText()
        {
            return this.termContainer.GetSelectedText();
        }

        /// <summary>
        /// Copies the selected text, if there is any, to the system clipboard.
        /// </summary>
        public void CopySelectionToClipboard() => this.termContainer.CopySelectionToClipboard();

        /// <summary>
        /// Reads the text or a list of files on the system clipboard and inserts it into
        /// the input buffer of the terminal.
        /// </summary>
        public void PasteFromClipboard() => this.termContainer.PasteFromClipboard();

        /// <summary>
        /// Resizes the terminal to the specified rows and columns.
        /// </summary>
        /// <param name="rows">Number of rows to display.</param>
        /// <param name="columns">Number of columns to display.</param>
        /// <param name="cancellationToken">Cancellation token for this task.</param>
        /// <returns>A <see cref="Task"/> representing the asynchronous operation.</returns>
        public async Task ResizeAsync(uint rows, uint columns, CancellationToken cancellationToken)
        {
            this.termContainer.Resize(rows, columns);

#pragma warning disable VSTHRD001 // Avoid legacy thread switching APIs
            await this.Dispatcher.BeginInvoke(
                new Action(delegate { this.terminalGrid.Margin = this.CalculateMargins(); }),
                System.Windows.Threading.DispatcherPriority.Render);
#pragma warning restore VSTHRD001 // Avoid legacy thread switching APIs
        }

        /// <summary>
        /// Resizes the terminal to the specified dimensions.
        /// </summary>
        /// <param name="rendersize">Rendering size for the terminal in device independent units.</param>
        /// <returns>A tuple of (int, int) representing the number of rows and columns in the terminal.</returns>
        public (int rows, int columns) TriggerResize(Size rendersize)
        {
            var dpiScale = VisualTreeHelper.GetDpi(this);
            rendersize.Width *= dpiScale.DpiScaleX;
            rendersize.Height *= dpiScale.DpiScaleY;

            if (rendersize.Width == 0 || rendersize.Height == 0)
            {
                return (0, 0);
            }

            this.termContainer.Resize(rendersize);

            return (this.Rows, this.Columns);
        }

        /// <inheritdoc/>
        protected override AutomationPeer OnCreateAutomationPeer()
        {
            var peer = FrameworkElementAutomationPeer.FromElement(this);
            if (peer == null)
            {
                // Provide our own automation peer here that just sets IsContentElement/IsControlElement to false
                // (aka AccessibilityView = Raw). This makes it not pop up in the UIA tree.
                peer = new TermControlAutomationPeer(this);
            }

            return peer;
        }

        /// <inheritdoc/>
        protected override void OnRenderSizeChanged(SizeChangedInfo sizeInfo)
        {
            var dpiScale = VisualTreeHelper.GetDpi(this);

            var newSizeWidth = (sizeInfo.NewSize.Width - this.scrollbar.ActualWidth) * dpiScale.DpiScaleX;
            newSizeWidth = newSizeWidth < 0 ? 0 : newSizeWidth;

            var newSizeHeight = sizeInfo.NewSize.Height * dpiScale.DpiScaleY;
            newSizeHeight = newSizeHeight < 0 ? 0 : newSizeHeight;

            this.termContainer.TerminalControlSize = new Size
            {
                Width = newSizeWidth,
                Height = newSizeHeight,
            };

            if (!this.AutoResize)
            {
                // Renderer will not resize on control resize. We have to manually calculate the margin to fill in the space.
                this.terminalGrid.Margin = this.CalculateMargins(sizeInfo.NewSize);

                // Margins stop resize events, therefore we have to manually check if more space is available and raise
                //  a resize event if needed.
                this.termContainer.RaiseResizedIfDrawSpaceIncreased();
            }

            base.OnRenderSizeChanged(sizeInfo);
        }

        /// <summary>
        /// Calculates the margins that should surround the terminal renderer, if any.
        /// </summary>
        /// <param name="controlSize">New size of the control. Uses the control's current size if not provided.</param>
        /// <returns>The new terminal control margin thickness in device independent units.</returns>
        private Thickness CalculateMargins(Size controlSize = default)
        {
            var dpiScale = VisualTreeHelper.GetDpi(this);
            double width = 0, height = 0;

            if (controlSize == default)
            {
                controlSize = new Size
                {
                    Width = this.terminalUserControl.ActualWidth,
                    Height = this.terminalUserControl.ActualHeight,
                };
            }

            // During initialization, the terminal renderer size will be 0 and the terminal renderer
            // draws on all available space. Therefore no margins are needed until resized.
            if (this.TerminalRendererSize.Width != 0)
            {
                width = controlSize.Width - (this.TerminalRendererSize.Width / dpiScale.DpiScaleX);
            }

            if (this.TerminalRendererSize.Height != 0)
            {
                height = controlSize.Height - (this.TerminalRendererSize.Height / dpiScale.DpiScaleY);
            }

            width -= this.scrollbar.ActualWidth;

            // Prevent negative margin size.
            width = width < 0 ? 0 : width;
            height = height < 0 ? 0 : height;

            return new Thickness(0, 0, width, height);
        }

        private void TerminalControl_GotFocus(object sender, RoutedEventArgs e)
        {
            e.Handled = true;
            this.termContainer.Focus();
        }

        private void Scrollbar_MouseWheel(object sender, MouseWheelEventArgs e)
        {
            // WPF scrollbars do not natively support wheel events, apparently, so we do this ourselves.
            var lineDelta = 120 / SystemParameters.WheelScrollLines;
            this.accumulatedDelta += e.Delta;

            if (this.accumulatedDelta < lineDelta && this.accumulatedDelta > -lineDelta)
            {
                return;
            }

            this.Dispatcher.InvokeAsync(() =>
            {
                var lines = -this.accumulatedDelta / lineDelta;
                this.scrollbar.Value += lines;
                this.accumulatedDelta = 0;

                this.termContainer.UserScroll((int)this.scrollbar.Value);
            });
        }

        private void TermControl_TerminalScrolled(object sender, (bool applyViewportTop, int viewportTop, int viewportHeight, int bufferHeight) e)
        {
#if DEBUG
            if (!this.Dispatcher.CheckAccess())
            {
                throw new Exception("DEVELOPER ERROR: Scroll callback received off main thread.");
            }
#endif

            // By contract, the native terminal component dispatches this callback
            // on our STA.
            this.internalScrollbarUpdate = true;
            this.scrollbar.Minimum = 0;
            this.scrollbar.Maximum = e.bufferHeight - e.viewportHeight;
            this.scrollbar.ViewportSize = e.viewportHeight;
            this.scrollbar.LargeChange = Math.Max(e.viewportHeight - 1, 0);

            if (e.applyViewportTop)
            {
                this.scrollbar.Value = e.viewportTop;
            }

            this.internalScrollbarUpdate = false;
        }

        private void Scrollbar_ValueChanged(object sender, EventArgs e)
        {
            if (!this.internalScrollbarUpdate)
            {
                this.termContainer.UserScroll((int)this.scrollbar.Value);
            }
        }

        private class TermControlAutomationPeer : UserControlAutomationPeer
        {
            public TermControlAutomationPeer(UserControl owner)
                : base(owner)
            {
            }

            protected override bool IsContentElementCore()
            {
                return false;
            }

            protected override bool IsControlElementCore()
            {
                return false;
            }
        }
    }
}
