using System.Xml;
using Microsoft.Build.Framework;

namespace CommonVersioningTargets
{
    public class CvtRewriteAppxManifest : Microsoft.Build.Utilities.Task
    {
        [Required]
        public string OldFile { get; set; }

        [Required]
        public string NewFile { get; set; }
                
        public string AppxManifestVersion { get; set; }
                
        public string AppxManifestPublisher { get; set; }
                
        public string AppxManifestPublisherDisplay { get; set; }

        public override bool Execute()
        {
            var doc = new XmlDocument();
            doc.PreserveWhitespace = true;
            doc.Load(this.OldFile);

            XmlElement root = doc.DocumentElement;
            XmlNamespaceManager nsmgr = new XmlNamespaceManager(doc.NameTable);
            nsmgr.AddNamespace(string.Empty, "http://schemas.microsoft.com/appx/2010/manifest");

            foreach (XmlNode node in root.GetElementsByTagName("Identity"))
            {
                XmlNode versionNode = node.SelectSingleNode("@Version");
                if (versionNode == null)
                {
                    Log.LogWarning("Couldn't find Version in manifest");
                }
                else
                {
                    versionNode.Value = AppxManifestVersion;
                }

                XmlNode pubNode = node.SelectSingleNode("@Publisher");
                if (pubNode == null)
                {
                    Log.LogWarning("Couldn't find Publisher in manifest");
                }
                else
                {
                    // pubNode.Value = "$(AppxManifestPublisher)";
                    if (pubNode.Value != AppxManifestPublisher)
                    {
                        Log.LogWarning(string.Format("{0}: Expected Publisher to be \"{1}\" - instead it is \"{2}\".", this.OldFile, AppxManifestPublisher, pubNode.Value));
                    }
                }

                break;
            }

            foreach (XmlNode pubNode in root.GetElementsByTagName("PublisherDisplayName"))
            {
                if (pubNode.Value != AppxManifestPublisherDisplay)
                {
                    Log.LogMessage(string.Format("{0}: Replacing PublisherDisplayName with {1}", this.OldFile, AppxManifestPublisherDisplay));
                    pubNode.InnerText = AppxManifestPublisherDisplay;
                }
            }

            doc.Save(this.NewFile);
            Log.LogMessage("Wrote {0}", this.NewFile);

            return true;
        }
    }
}
