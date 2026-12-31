using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Navigation;
using Serilog;

namespace XAmp
{
    public sealed partial class MainPage : Page
    {
        public MainPage()
        {
            this.InitializeComponent();
            Log.Information("MainPage initialized");
        }

        protected override void OnNavigatedTo(NavigationEventArgs e)
        {
            base.OnNavigatedTo(e);
            Log.Debug("Navigated to MainPage");
        }
    }
}
